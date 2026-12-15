#include "github_feed.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTimeZone>

namespace updates {
namespace {
constexpr int maxNotes = 4 * 1024 * 1024;
constexpr int maxList = 16 * 1024 * 1024;
constexpr int pageSize = 50;
const QString api = QStringLiteral("https://api.github.com/repos/");

bool stable(const QJsonObject &r)
{
    return !r.value("draft").toBool() && !r.value("prerelease").toBool() &&
           !numeric(r.value("tag_name").toString()).isNull();
}
} // namespace

GitHubFeed::GitHubFeed(QNetworkAccessManager &network, QString repository, QString cacheFile, QStringList stopHeadings)
    : network_(network), repository_(std::move(repository)), cacheFile_(std::move(cacheFile)),
      stopHeadings_(std::move(stopHeadings))
{
    QFile file(cacheFile_);
    if (!cacheFile_.isEmpty() && file.open(QIODevice::ReadOnly) && file.size() <= maxNotes)
        cached_ = parseFeed(file.read(maxNotes));
}

QUrl GitHubFeed::page(const QString &tag) const
{
    const auto base = "https://github.com/" + repository_ + "/releases";
    return QUrl(numeric(tag).isNull() ? base : base + "/tag/" + tag);
}

void GitHubFeed::get(const QUrl &url, int limit, Response done)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", repository_.toUtf8() + " release-feed");
    request.setTransferTimeout(15000);
    auto *reply = network_.get(request);
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QIODevice::readyRead, this, [reply, limit] {
        if (reply->bytesAvailable() > limit) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, limit, done = std::move(done)] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > limit) {
            done({}, reply->bytesAvailable() > limit ? QStringLiteral("发布信息过大") : reply->errorString());
            return;
        }
        done(reply->readAll(), {});
    });
}

// The last 20:00 UTC snapshot and Monday 00:00 UTC minus a three-day soak.
// Each build has to pass the project's CI before it can be published.
QDateTime GitHubFeed::cutoff(const QString &channel, QDateTime now)
{
    now = now.toUTC();
    if (channel == "daily") {
        const auto daily = QDateTime(now.date(), QTime(20, 0), QTimeZone::UTC);
        return now < daily ? daily.addDays(-1) : daily;
    }
    if (channel == "stable")
        return QDateTime(now.date().addDays(1 - now.date().dayOfWeek() - 3), QTime(0, 0), QTimeZone::UTC);
    return {};
}

void GitHubFeed::check(const QString &channel, CheckResult done)
{
    const auto until = cutoff(channel, QDateTime::currentDateTimeUtc());
    if (!until.isValid()) {
        get(QUrl(api + repository_ + "/releases/latest"), maxNotes, [done](const QByteArray &bytes, QString error) {
            const auto r = QJsonDocument::fromJson(bytes).object();
            if (error.isEmpty() && !stable(r)) error = QStringLiteral("没有可识别的正式版本");
            done(error.isEmpty() ? r : QJsonObject{}, error);
        });
        return;
    }
    get(QUrl(api + repository_ + "/releases?per_page=100"), maxList, [done, until](const QByteArray &bytes, QString error) {
        const auto list = QJsonDocument::fromJson(bytes);
        if (error.isEmpty() && !list.isArray()) error = QStringLiteral("版本列表无效");
        QJsonObject selected;
        for (const auto &value : list.array()) {
            const auto r = value.toObject();
            const auto published = QDateTime::fromString(r.value("published_at").toString(), Qt::ISODate);
            if (!stable(r) || !published.isValid() || published > until) continue;
            if (numeric(r.value("tag_name").toString()) > numeric(selected.value("tag_name").toString())) selected = r;
        }
        if (error.isEmpty() && selected.isEmpty()) error = QStringLiteral("最近 100 次发布中没有符合此渠道的版本");
        done(selected, error);
    });
}

void GitHubFeed::remember(const History &items)
{
    if (items.isEmpty()) return;
    cached_ = selectRange(items + cached_, {}, items.first().version, 100);
    const auto bytes = serialize(cached_);
    if (cacheFile_.isEmpty() || bytes.size() > maxNotes) return;
    QDir().mkpath(QFileInfo(cacheFile_).absolutePath());
    QSaveFile out(cacheFile_);
    if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size()) out.commit();
}

void GitHubFeed::notes(const QString &target, NotesResult done, bool refresh)
{
    const int generation = ++generation_;
    if (numeric(target).isNull()) {
        done({}, QStringLiteral("没有可比较的发行版本"));
        return;
    }
    if (!refresh && !cached_.isEmpty() && cached_.first().version == target) {
        done(cached_, {});
        return;
    }
    const QUrl asset(page().toString() + "/download/" + target + "/changelog.json");
    get(asset, maxNotes, [this, target, generation, done](const QByteArray &bytes, const QString &) {
        if (generation != generation_) return;
        const auto list = selectRange(parseFeed(bytes), {}, target, 100);
        if (list.isEmpty() || list.first().version != target) {
            historyPage(1, target, generation, {}, done);
            return;
        }
        remember(list);
        done(cached_, {});
    });
}

void GitHubFeed::historyPage(int page, const QString &target, int generation, History items, NotesResult done)
{
    const auto path = QString("/releases?per_page=%1&page=%2").arg(pageSize).arg(page);
    get(QUrl(api + repository_ + path), maxList,
        [this, page, target, generation, items = std::move(items), done](const QByteArray &bytes, QString error) mutable {
        if (generation != generation_) return;
        const auto doc = QJsonDocument::fromJson(bytes);
        if (error.isEmpty() && !doc.isArray()) error = QStringLiteral("历史版本列表无效");
        const auto list = doc.array();
        for (const auto &value : list) {
            const auto r = value.toObject();
            if (stable(r)) items.append(parseMarkdown(r.value("tag_name").toString(), r.value("body").toString(), stopHeadings_));
        }
        items = selectRange(items, {}, target, 100);
        if (error.isEmpty() && list.size() == pageSize && items.size() < 101 && page < 4) {
            historyPage(page + 1, target, generation, std::move(items), done);
            return;
        }
        if (error.isEmpty() && list.size() == pageSize && items.size() < 101)
            error = QStringLiteral("仅取得部分历史版本");
        if (error.isEmpty()) remember(items);
        done(items.isEmpty() ? cached_ : items, error);
    });
}
} // namespace updates
