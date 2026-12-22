#ifndef DESKTOP_EQUIPMENT_DETAIL_CARD_H
#define DESKTOP_EQUIPMENT_DETAIL_CARD_H

#include <algorithm>
#include <functional>

#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonObject>
#include <QMenu>
#include <QScrollBar>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>

#include "../icon_atlas.h"
#include "equipment_enhancement.h"

namespace desktop {

class EquipmentDetailCard final : public QTextBrowser
{
public:
    explicit EquipmentDetailCard(QWidget *parent = nullptr, bool compact = false) : QTextBrowser(parent), compact_(compact)
    {
        setFrameShape(QFrame::NoFrame);
        setOpenLinks(false);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setStyleSheet(QStringLiteral(
            "QTextBrowser { background: #132221; color: white; border: none; border-radius: 4px; }"
            "QScrollBar:vertical { background: #132221; width: 8px; margin: 0; }"
            "QScrollBar::handle:vertical { background: #405b53; min-height: 24px; border-radius: 4px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));
        // Use the workbench's bundled CJK font on systems without the Windows typeface.
        auto text_font = font();
#ifdef Q_OS_WIN
        text_font.setFamily(QStringLiteral("SimHei"));
#endif
        text_font.setPixelSize(compact ? 14 : 22);
        text_font.setWeight(QFont::Normal);
        setFont(text_font);
        setViewportMargins(0, compact ? 0 : 8, 0, 0);
        document()->setDocumentMargin(compact ? 12 : 15);
        stoneMenu_.setObjectName("equipmentStoneMenu");
        connect(this, &QTextBrowser::highlighted, this, [this](const QUrl &url) {
            if (url.scheme() != "refine" && url.scheme() != "socket" && url.scheme() != "enchant") {
                setExtraSelections({});
                return;
            }
            QTextEdit::ExtraSelection hover;
            hover.cursor = LinkCursor(url.toString());
            if (hover.cursor.isNull()) return;
            hover.format.setBackground(QColor("#284640"));
            hover.format.setForeground(QColor("#ffdc51"));
            setExtraSelections({hover});
        });
        connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
            if (url.scheme() == "https" && url.host() == "www.jx3box.com" && url.path().startsWith("/item/view/")) {
                QDesktopServices::openUrl(url);
                return;
            }
            bool ok = false;
            const int index = url.path().toInt(&ok);
            if (!ok || !enhance || item_.isEmpty()) return;
            if (url.scheme() == "refine" && index >= 0 && index <= item_.value("max_refine").toInt()) {
                auto updated = item_;
                updated.insert("refine_level", index);
                enhance(updated);
            } else if (url.scheme() == "enchant") {
                auto link = LinkCursor(url.toString());
                if (link.isNull()) return;
                link.setPosition(link.selectionStart());
                ChooseEnchant(viewport()->mapToGlobal(cursorRect(link).bottomLeft()));
            } else if (url.scheme() == "socket" && index >= 0 && index < item_.value("diamonds").toArray().size()) {
                auto link = LinkCursor(url.toString());
                if (link.isNull()) return;
                link.setPosition(link.selectionStart());
                ChooseStone(index, viewport()->mapToGlobal(cursorRect(link).bottomLeft()));
            }
        });
    }

    std::function<QPixmap(int)> icon;
    std::function<void(const QJsonObject &)> enhance;

    void SetItem(const QJsonObject &item, const QJsonObject &loadout, const QString &slot)
    {
        stoneMenu_.hide();
        enchantMenu_.hide();
        setExtraSelections({});
        const auto scroll = item_.value("id") == item.value("id") ? verticalScrollBar()->value() : 0;
        item_ = item;
        SetContentHtml(Html(item, loadout, slot, compact_ ? Display::Compact : Display::Details));
        verticalScrollBar()->setValue(scroll);
    }

    void SetContentHtml(const QString &html)
    {
        if (compact_) {
            QString preview = html;
            preview.replace("font-size:22px", "font-size:14px").replace("font-size:20px", "font-size:12px");
            QTextBrowser::setHtml(preview);
            return;
        }
        QTextBrowser::setHtml(html);
        // Qt's percentage line height scales image rows differently from browser CSS.
        for (auto block = document()->begin(); block.isValid(); block = block.next()) {
            QTextCursor cursor(block);
            auto        format = block.blockFormat();
            int         height = 33;
            for (auto fragment = block.begin(); !fragment.atEnd(); ++fragment) {
                if (fragment.fragment().charFormat().isImageFormat() &&
                    fragment.fragment().charFormat().toImageFormat().height() >= 30)
                {
                    height = 38;
                }
            }
            format.setLineHeight(height, QTextBlockFormat::FixedHeight);
            cursor.setBlockFormat(format);
        }
    }

    void RefreshIcon(int id, const QPixmap &pixmap)
    {
        document()->addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("jx3icon:%1").arg(id)), pixmap);
        document()->markContentsDirty(0, document()->characterCount());
        viewport()->update();
    }

    static QString QualityColor(int quality)
    {
        switch (quality) {
            case 5: return QStringLiteral("#ff9600");
            case 4: return QStringLiteral("#ff00ff");
            case 3: return QStringLiteral("#0070ff");
            case 2: return QStringLiteral("#00c848");
            default: return QStringLiteral("#ffffff");
        }
    }

    static QString PlainDescription(const QString &text)
    {
        // Game descriptions use <text text="..." font=...>, not HTML.
        static const QRegularExpression gameText(QStringLiteral("text\\s*=\\s*\"([^\"]*)\""), QRegularExpression::CaseInsensitiveOption);
        auto        matches = gameText.globalMatch(text);
        QStringList parts;
        while (matches.hasNext()) {
            parts << matches.next().captured(1);
        }
        QString result = parts.isEmpty() ? text : parts.join(QStringLiteral("，"));
        result.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
        return result;
    }

    enum class Display { Tooltip, Compact, Details };

    static QString Html(const QJsonObject &item, const QJsonObject &loadout, const QString &slot, Display display = Display::Tooltip)
    {
        const QString start =
            QStringLiteral("<html><head><style>"
                           "body { font-size:22px; font-weight:normal; color:#ffffff; }"
                           "p { margin:0; line-height:125%; }"
                           "a { color:#00dfff; text-decoration:none; }"
                           "</style></head><body>");
        if (item.isEmpty()) {
            return start + Row(slot.toHtmlEscaped() + QStringLiteral(" · 未装备")) +
                   Row(QStringLiteral("点击部位图标选择装备"), "#acaeb1") + "</body></html>";
        }

        const int     MAXIMUM = std::clamp(Value(item, { "max_refine", "MaxStrengthLevel" }).toInt(), 0, 12);
        const auto    current = Value(item, { "refine_level", "refineLevel" });
        const int     REFINED = std::clamp(current.toInt(), 0, MAXIMUM);
        const bool compact = display == Display::Compact;
        const bool interactive = display != Display::Tooltip;
        const auto name = Span(Value(item, { "name", "Name" }).toString().toHtmlEscaped(),
                               QualityColor(Value(item, { "quality", "Quality" }).toInt()));
        const auto type = Value(item, { "type", "TypeLabel" }).toString().toHtmlEscaped();
        // Leave space for the reset link even on eight-star items at 960 px.
        const int starSize = compact ? (MAXIMUM > 6 ? 15 : 18) : 22;
        QString stars;
        for (int i = 1; i <= MAXIMUM; ++i) {
            const bool filled = i <= REFINED;
            const auto star = QStringLiteral("<span style='font-family:Arial; font-size:%1px; color:%2'>%3</span>")
                                  .arg(starSize)
                                  .arg(filled ? "#ffdc51" : "#acaeb1", filled ? QStringLiteral("★") : QStringLiteral("☆"));
            stars += interactive ? QStringLiteral("<a href='refine:%1' title='精炼至 %1 级'>%2&#8201;</a>").arg(i).arg(star) : star;
        }
        QString status = current.isUndefined() ? QStringLiteral("精炼上限: %1").arg(MAXIMUM)
                                              : QStringLiteral("精炼等级: %1 / %2").arg(REFINED).arg(MAXIMUM);
        if (compact) status = QStringLiteral("精炼 %1/%2").arg(REFINED).arg(MAXIMUM);
        status = Span(status, "#7ee3a3");
        const auto clear = interactive && REFINED > 0 ? QStringLiteral("<a href='refine:0' title='清除精炼等级'>清零</a>") : QString();
        const auto header = QStringLiteral("<table width='100%' cellspacing='0' cellpadding='0'><tr><td>%1</td>"
                                           "<td align='right' valign='middle' style='font-size:20px'>%2</td></tr></table>");
        QString html = start;
        if (compact) {
            html += header.arg(name + QStringLiteral("　") + Span(type, "#acaeb1"), status);
            html += header.arg(stars, clear);
        } else {
            html += header.arg(name + " " + stars, status + " " + clear);
            html += Row(type);
        }
        const auto swords = item.value("swords").toObject();
        if (!swords.isEmpty()) {
            for (const auto *key : {"light", "heavy"}) {
                const auto sword = swords.value(key).toObject();
                html += Row(QStringLiteral("%1 · %2　武伤 %3")
                                .arg(sword.value("name").toString().toHtmlEscaped(),
                                     sword == swords.value("light").toObject() ? QStringLiteral("轻剑") : QStringLiteral("重剑"))
                                .arg(sword.value("damage").toInt()));
            }
        }
        const auto ATTRIBUTES  = item.value("attributes").toArray();
        for (const auto &value : ATTRIBUTES) {
            const auto ATTRIBUTE = value.toObject();
            if (!swords.isEmpty() && ATTRIBUTE.value("type").toString().startsWith("atMeleeWeapon")) continue;
            QString    label     = PlainDescription(ATTRIBUTE.value("label").toString());
            if (ATTRIBUTE.value("type") == "atMeleeWeaponDamageBase" && item.contains("weapon_rand")) {
                const int low = ATTRIBUTE.value("value").toInt();
                const int range = item.value("weapon_rand").toInt();
                label = QStringLiteral("武器伤害 %1–%2（平均 %3）").arg(low).arg(low + range).arg(low + range / 2);
            }
            if (ATTRIBUTE.value("color").toString() == "white" &&
                (label.startsWith(QStringLiteral("体质")) || label.startsWith(QStringLiteral("身法")) ||
                 label.startsWith(QStringLiteral("力道")) || label.startsWith(QStringLiteral("元气")) ||
                 label.startsWith(QStringLiteral("根骨"))))
            {
                label.replace(QStringLiteral("提高"), QStringLiteral("+"));
            }
            html += Row(label.toHtmlEscaped() + Increment(equipment::AttributeBonus(ATTRIBUTE, REFINED)),
                        ATTRIBUTE.value("color").toString() == "green" ? "#00c848" : "#ffffff");
        }
        if (ATTRIBUTES.isEmpty()) {
            html += Row(QStringLiteral("暂无属性数据"), "#acaeb1");
        }
        const auto holes = Entries(Value(item, { "diamonds", "Diamonds" }));
        const auto levels = item.value("stone_levels").toArray();
        for (int i = 0; i < holes.size(); ++i) {
            const auto value = holes.at(i);
            if (!value.isString() && !value.toObject().contains("value")) {
                html += Effect(value, QStringLiteral("镶嵌孔："), "#00c848", 24);
                continue;
            }
            const int level = std::clamp(levels.at(i).toInt(), 0, equipment::MaxStoneLevel);
            auto row = QStringLiteral("<img src='%1' width='%2' height='%2' style='vertical-align:middle'> %3")
                           .arg(equipment::StoneIcon(level)).arg(compact ? 22 : 28)
                           .arg(Span(equipment::SocketLabel(value, level).toHtmlEscaped(), level ? "#00db63" : "#a6bdb6"));
            if (interactive) {
                row = QStringLiteral("<a href='socket:%1' title='选择第 %2 孔的五行石'>%3</a>").arg(i).arg(i + 1).arg(row);
            }
            html += QStringLiteral("<p style='margin-top:4px'>%1</p>").arg(row);
        }

        const auto skill = equipment::ActiveSkill(item);
        if (!skill.isEmpty()) {
            if (!swords.isEmpty()) {
                html += Row(QStringLiteral("轻剑　/use %1").arg(swords.value("light").toObject().value("name").toString().toHtmlEscaped()), "#86d7ff");
            }
            html += Row(QStringLiteral("%1　/use %2").arg(swords.isEmpty() ? QStringLiteral("主动技能") : QStringLiteral("重剑"),
                                                        skill.toHtmlEscaped()), "#86d7ff");
        }
        const auto enchant = item.value("attached_enchant").toString();
        if (interactive && !equipment::Enchants(slot).isEmpty()) {
            const auto text = enchant.isEmpty() ? QStringLiteral("未附魔") : enchant.toHtmlEscaped();
            html += Row(QStringLiteral("<a href='enchant:0' title='选择或移除此件装备的大附魔'>大附魔　%1 ▾</a>").arg(text));
        } else if (!enchant.isEmpty()) {
            html += Row(QStringLiteral("大附魔　") + enchant.toHtmlEscaped(), "#86d7ff");
        }

        const auto REQUIRED = Value(item, { "require_level", "RequireLevel" });
        if (!REQUIRED.isUndefined() && !REQUIRED.isNull()) {
            html += Row(QStringLiteral("需要等级%1").arg(REQUIRED.toInt()));
        }
        const auto DURABILITY     = Value(item, { "durability", "Durability" });
        const auto MAX_DURABILITY = Value(item, { "max_durability", "MaxDurability" });
        if (MAX_DURABILITY.toInt() > 0) {
            html += QStringLiteral("<p style='margin-top:6px'>%1</p>")
                        .arg(DURABILITY.isUndefined() || DURABILITY.isNull()
                                 ? QStringLiteral("耐久度上限：%1").arg(MAX_DURABILITY.toInt())
                                 : QStringLiteral("耐久度：%1/%2").arg(DURABILITY.toInt()).arg(MAX_DURABILITY.toInt()));
        }
        for (const auto &value : Entries(Value(item, { "enchantments", "enchant" }))) {
            html += Effect(value, {}, "#7e7eff", 32);
        }
        for (const auto &value : Entries(item.value("effects"))) {
            html += Effect(value, {}, "#7e7eff", 32);
        }

        const auto    set      = Value(item, { "set", "Set" }).toObject();
        const QString SET_NAME = set.value("name").toString();
        if (!SET_NAME.isEmpty()) {
            QJsonObject prospective = loadout;
            prospective.insert(slot, item);
            int count = 0;
            for (const auto &equipped : prospective) {
                if (equipment::SetKey(Value(equipped.toObject(), { "set", "Set" }).toObject()) == equipment::SetKey(set)) {
                    ++count;
                }
            }
            const auto SIBLINGS = set.value("siblings").toArray();
            html += Gap() + Row(SET_NAME.toHtmlEscaped() +
                                    (SIBLINGS.isEmpty() ? QStringLiteral("(%1件)").arg(count)
                                                        : QStringLiteral("(%1/%2)").arg(count).arg(SIBLINGS.size())),
                                "#ffff00");
            for (const auto &sibling : SIBLINGS) {
                html += Row(sibling.toString().toHtmlEscaped(), "#acaeb1");
            }
            html                      += Gap();
            const auto     BONUSES     = set.value("attributes").toObject();
            QList<QString> thresholds  = BONUSES.keys();
            std::sort(thresholds.begin(), thresholds.end(), [](const QString &a, const QString &b) {
                return a.toInt() < b.toInt();
            });
            for (const auto &threshold : thresholds) {
                html += Row(QStringLiteral("[%1] %2").arg(threshold.toHtmlEscaped(),
                                                          PlainDescription(BONUSES.value(threshold).toString()).toHtmlEscaped()),
                            threshold.toInt() > 0 && count >= threshold.toInt() ? "#00c848" : "#acaeb1");
            }
        }
        html             += Gap();
        const auto LEVEL  = Value(item, { "level", "Level" });
        if (!LEVEL.isUndefined()) {
            const int bonus = item.value("level_refine_bonus").toInt(equipment::RefineBonus(LEVEL.toInt(), REFINED));
            html += Row(QStringLiteral("品质等级 %1").arg(LEVEL.toInt()) + Increment(bonus), "#ffff00");
        }
        const auto SCORE = Value(item, { "score", "Score" });
        if (!SCORE.isUndefined()) {
            html += Row(QStringLiteral("装备分数 %1").arg(SCORE.toInt()) +
                            Increment(item.value("score_refine_bonus"), item.value("score_enchant_bonus")),
                        "#ff9600");
        } else if (item.contains("stone_levels")) {
            const auto score = equipment::Score(item);
            html += Row(QStringLiteral("装备分数 %1").arg(score.base) + Increment(score.refinement, score.stones), "#ff9600");
        }
        const QString SOURCE = Source(Value(item, { "source", "GetSource" }));
        if (!SOURCE.isEmpty()) {
            html += Row(
                QStringLiteral("<span style=\"font-family:'Microsoft YaHei UI'; font-size:20px\">装备来源：%1</span>")
                    .arg(SOURCE.toHtmlEscaped()));
        }
        const QString                   ID = item.value("id").toString();
        static const QRegularExpression itemId(QStringLiteral("^\\d+_\\d+$"));
        if (itemId.match(ID).hasMatch()) {
            html += Row(QStringLiteral("<a href='https://www.jx3box.com/item/view/%1'>↗ 查看装备百科词条</a>").arg(ID));
        }
        return html + "</body></html>";
    }

protected:
    QVariant loadResource(int type, const QUrl &url) override
    {
        if (type == QTextDocument::ImageResource && url.scheme() == "jx3icon") {
            return icon ? icon(url.path().toInt()) : QVariant();
        }
        if (type == QTextDocument::ImageResource && url.toString().startsWith(":/desktop/equipment/stone_")) {
            return IconArtwork(QPixmap(url.toString()));
        }
        return {};
    }

private:
    const bool compact_;
    QJsonObject item_;
    QMenu stoneMenu_{this};
    QMenu enchantMenu_{this};

    void ChooseEnchant(const QPoint &anchor)
    {
        enchantMenu_.clear();
        enchantMenu_.setObjectName("equipmentEnchantMenu");
        auto choices = equipment::Enchants(item_.value("type").toString());
        if (choices.isEmpty()) return;
        choices.append(QString{});
        for (const auto &name : choices) {
            if (name.isEmpty()) enchantMenu_.addSeparator();
            auto *action = enchantMenu_.addAction(name.isEmpty() ? QStringLiteral("移除大附魔") : name);
            action->setEnabled(name != item_.value("attached_enchant").toString());
            connect(action, &QAction::triggered, this, [this, name] {
                auto updated = item_;
                if (name.isEmpty()) updated.remove("attached_enchant");
                else updated.insert("attached_enchant", name);
                enhance(updated);
            });
        }
        enchantMenu_.popup(anchor);
    }

    // An image and its caption occupy multiple fragments of the same link.
    QTextCursor LinkCursor(const QString &link) const
    {
        QTextCursor cursor;
        for (auto block = document()->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const auto fragment = it.fragment();
                if (fragment.charFormat().anchorHref() != link) {
                    if (!cursor.isNull()) return cursor;
                    continue;
                }
                if (cursor.isNull()) {
                    cursor = QTextCursor(block);
                    cursor.setPosition(fragment.position());
                }
                cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
            }
            if (!cursor.isNull()) break;
        }
        return cursor;
    }

    void ChooseStone(int index, const QPoint &anchor)
    {
        stoneMenu_.clear();
        const auto hole = item_.value("diamonds").toArray().at(index);
        const int base = equipment::SocketBase(hole);
        const int current = item_.value("stone_levels").toArray().at(index).toInt();
        auto *title = stoneMenu_.addAction(QStringLiteral("第 %1 孔 · %2").arg(index + 1).arg(equipment::SocketName(equipment::SocketDescription(hole))));
        title->setEnabled(false);
        for (int level = 1; level <= equipment::MaxStoneLevel; ++level) {
            AddStoneAction(index, level, current,
                           QStringLiteral("%1 级五行石　+%2").arg(level).arg(equipment::StoneBonus(base, level)));
        }
        stoneMenu_.addSeparator();
        AddStoneAction(index, 0, current, QStringLiteral("摘除五行石"));
        stoneMenu_.popup(anchor);
    }

    void AddStoneAction(int index, int level, int current, const QString &text)
    {
        auto *action = stoneMenu_.addAction(QIcon(IconArtwork(QPixmap(equipment::StoneIcon(level)))), text);
        action->setData(level);
        action->setCheckable(true);
        action->setChecked(level == current);
        action->setEnabled(level != current);
        connect(action, &QAction::triggered, this, [this, index, level] {
            auto updated = item_;
            auto levels = updated.value("stone_levels").toArray();
            if (index >= levels.size()) return;
            levels.replace(index, level);
            updated.insert("stone_levels", levels);
            enhance(updated);
        });
    }

    static QJsonValue Value(const QJsonObject &item, std::initializer_list<const char *> keys)
    {
        for (const auto *key : keys) {
            if (item.contains(key)) {
                return item.value(key);
            }
        }
        return QJsonValue(QJsonValue::Undefined);
    }

    static QJsonArray Entries(const QJsonValue &value)
    {
        if (value.isArray()) {
            return value.toArray();
        }
        if (value.isObject() || value.isString()) {
            return { value };
        }
        return {};
    }

    static QString Span(const QString &html, const QString &color)
    {
        return QStringLiteral("<span style='color:%1'>%2</span>").arg(color, html);
    }

    static QString Row(const QString &html, const QString &color = QStringLiteral("#ffffff"))
    {
        return QStringLiteral("<p style='color:%1'>%2</p>").arg(color, html);
    }

    static QString Gap() { return QStringLiteral("<p style='font-size:20px; line-height:125%'>&nbsp;</p>"); }

    static QString Increment(const QJsonValue &value, const QJsonValue &additional = {})
    {
        QStringList numbers;
        for (const auto &bonus : { value, additional }) {
            if (bonus.isDouble() && (bonus.toInt() != 0)) {
                numbers << (bonus.toInt() > 0 ? QStringLiteral("+") : QString()) + QString::number(bonus.toInt());
            }
        }
        return numbers.isEmpty() ? QString() : QStringLiteral(" ") + Span("(" + numbers.join(QString()) + ")", "#7ee3a3");
    }

    static QString Effect(const QJsonValue &value, const QString &prefix, const QString &color, int size)
    {
        const auto object = value.toObject();
        const int  ID     = Value(object, { "icon_id", "icon", "IconID" }).toInt();
        const QString LABEL = value.isString() ? value.toString() : Value(object, { "label", "description", "name" }).toString();
        if (LABEL.isEmpty()) {
            return {};
        }
        QString image;
        if (ID > 0) {
            image = QStringLiteral("<img src='%1' width='%2' height='%2' style='vertical-align:middle'> ")
                        .arg(QStringLiteral("jx3icon:%1").arg(ID))
                        .arg(size);
        }
        return Row(image + prefix + PlainDescription(LABEL).toHtmlEscaped(), color);
    }

    static QString Source(const QJsonValue &value)
    {
        if (value.isString()) {
            return value.toString();
        }
        QStringList sources;
        for (const auto &entry : Entries(value)) {
            if (entry.isString()) {
                sources << entry.toString();
                continue;
            }
            const auto  SOURCE = entry.toObject();
            QString     text   = SOURCE.value("label").toString();
            QStringList children;
            for (const auto &child : SOURCE.value("children").toArray()) {
                const auto LABEL = child.isObject() ? child.toObject().value("label").toString() : child.toString();
                if (!LABEL.isEmpty()) {
                    children << LABEL;
                }
            }
            if (!children.isEmpty()) {
                text += QStringLiteral("（%1）").arg(children.join(QStringLiteral("，")));
            }
            if (!text.isEmpty()) {
                sources << text;
            }
        }
        return sources.join(QStringLiteral(" / "));
    }
};

} // namespace desktop
#endif
