#include "release_notes.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace updates {
namespace {
struct Category {
    QString id, label;
    QStringList aliases;
    bool secondary = false;
};

const QList<Category> categories{
    {"feature", "新功能", {"features", "new features", "feat", "功能", "新特性"}},
    {"improvement", "改进", {"improvements", "优化", "improve"}},
    {"performance", "性能改进", {"perf", "performance improvements", "性能优化", "性能"}},
    {"fix", "错误修复", {"bug fixes", "bug fix", "fixes", "bugfixes", "bug修复", "bug 修复", "缺陷修复", "修复"}},
    {"security", "安全", {}},
    {"change", "其他变更", {"changes", "更新", "变更"}},
    {"documentation", "文档", {"docs"}, true},
    {"other", "其他更新", {"others", "build system", "ci", "tests", "refactoring", "维护", "重构", "构建系统", "测试"}, true},
};

QString category(QString heading)
{
    static const QRegularExpression suffix(R"(\s*(?:[（(]\d+[)）]|[:：])\s*$)");
    heading = heading.simplified().toLower().remove(suffix).trimmed();
    for (const auto &cat : categories) {
        if (cat.id == heading || cat.label == heading || cat.aliases.contains(heading)) return cat.id;
    }
    return "other";
}
} // namespace

QVersionNumber numeric(const QString &tag)
{
    static const QRegularExpression pattern(R"(^v?[0-9]{1,9}(?:\.[0-9]{1,9}){1,3}$)");
    if (!pattern.match(tag).hasMatch()) return {};
    return QVersionNumber::fromString(QStringView(tag).mid(tag.startsWith('v') ? 1 : 0)).normalized();
}

QString displayVersion(const QString &tag)
{
    return tag.startsWith('v') ? tag : "v" + tag;
}

QByteArray serialize(const History &history)
{
    QJsonArray releases;
    for (const auto &r : history) {
        QJsonArray items;
        for (const auto &c : r.changes) {
            items.append(QJsonObject{{"type", c.type}, {"scope", c.scope}, {"title", c.title}, {"breaking", c.breaking}});
        }
        releases.append(QJsonObject{{"version", r.version}, {"changes", items}});
    }
    return QJsonDocument(QJsonObject{{"schema", 1}, {"releases", releases}}).toJson(QJsonDocument::Compact);
}

History parseFeed(const QByteArray &bytes)
{
    const auto root = QJsonDocument::fromJson(bytes).object();
    if (root.value("schema").toInt() != 1) return {};
    History history;
    const auto releases = root.value("releases").toArray();
    for (const auto &value : releases) {
        const auto obj = value.toObject();
        Release release{obj.value("version").toString(), {}};
        if (numeric(release.version).isNull() || !obj.value("changes").isArray()) continue;
        const auto changes = obj.value("changes").toArray();
        for (const auto &item : changes) {
            const auto c = item.toObject();
            const auto title = c.value("title").toString().trimmed();
            if (!title.isEmpty())
                release.changes.append(Change{category(c.value("type").toString()), c.value("scope").toString(),
                                              title, c.value("breaking").toBool()});
        }
        history.append(release);
    }
    return history;
}

Release parseMarkdown(const QString &version, const QString &body, const QStringList &stopHeadings)
{
    static const QRegularExpression header(R"(^(#{1,6})\s+(.+?)\s*#*$)");
    static const QRegularExpression bullet(R"(^[-*+]\s+)");
    static const QRegularExpression credit(R"(\s+by .+ in (?:\[`[a-f0-9]+`\]|[a-f0-9]{7,40}\b).*$)");
    static const QRegularExpression scoped(R"(^\*\*([^*]+)\*\*\s*[·:：]\s*)");
    static const QRegularExpression summary(R"(^共 \d+ 个非合并提交)");
    Release result{version, {}};
    QString kind = "change";
    int skip = 0;
    for (auto line : body.split('\n')) {
        line = line.trimmed();
        if (line.isEmpty()) continue;
        const auto h = header.match(line);
        if (h.hasMatch()) {
            const int level = h.capturedLength(1);
            const auto title = h.captured(2);
            if (skip && level > skip) continue;
            skip = 0;
            if (stopHeadings.contains(title)) break;
            if (QStringList{"install", "安装", "download", "下载", "contributors"}.contains(title.toLower())) {
                skip = level;
                continue;
            }
            kind = title.compare("changelog", Qt::CaseInsensitive) == 0 ? "change" : category(title);
            continue;
        }
        if (skip || summary.match(line).hasMatch() || line == "---" || line.startsWith("![") ||
            line.startsWith('|') || line.startsWith("<!--") || line.startsWith("**Full Changelog**")) continue;
        line.remove(bullet).remove(credit);
        const bool breaking = line.startsWith("**破坏性变更** ");
        if (breaking) line.remove(0, QStringLiteral("**破坏性变更** ").size());
        const auto prefix = scoped.match(line);
        const auto scope = prefix.captured(1);
        if (prefix.hasMatch()) line.remove(0, prefix.capturedLength());
        line.replace("\\_", "_").replace("\\*", "*").replace("\\[", "[").replace("\\]", "]")
            .replace("\\`", "`").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&");
        if (!line.isEmpty()) result.changes.append(Change{kind, scope, line, breaking});
    }
    return result;
}

History selectRange(History releases, const QString &after, const QString &through, int before)
{
    const auto top = numeric(through), floor = numeric(after);
    History result;
    QSet<QVersionNumber> seen;
    for (const auto &r : std::as_const(releases)) {
        const auto v = numeric(r.version);
        if (v.isNull() || v > top || seen.contains(v)) continue;
        if (before <= 0 && (floor.isNull() ? v != top : v <= floor)) continue;
        seen.insert(v);
        result.append(r);
    }
    std::sort(result.begin(), result.end(), [](const Release &a, const Release &b) {
        return numeric(a.version) > numeric(b.version);
    });
    // A local build may not have a matching published tag.
    const int count = before + (!result.isEmpty() && numeric(result.first().version) == top ? 1 : 0);
    if (before > 0 && result.size() > count) result.resize(count);
    return result;
}

QList<Section> groupChanges(const History &newestFirst, const QStringList &interests)
{
    QList<Section> result;
    for (const auto &cat : categories) {
        Section section{cat.label, {}, cat.secondary};
        QList<Item> rest;
        QSet<QString> seen;
        for (const auto &r : newestFirst) {
            for (const auto &c : r.changes) {
                if (c.type != cat.id) continue;
                const QString title = (c.breaking ? QStringLiteral("破坏性变更 · ") : QString()) + c.title;
                if (seen.contains(title)) continue;
                seen.insert(title);
                const bool relevant = std::any_of(interests.cbegin(), interests.cend(), [&](const QString &word) {
                    return !word.isEmpty() && (c.scope.compare(word, Qt::CaseInsensitive) == 0 ||
                                              title.contains(word, Qt::CaseInsensitive));
                });
                (relevant ? section.items : rest).append(Item{title, r.version});
                if (c.breaking) section.secondary = false;
            }
        }
        section.items += rest;
        if (!section.items.isEmpty()) result.append(section);
    }
    return result;
}
} // namespace updates
