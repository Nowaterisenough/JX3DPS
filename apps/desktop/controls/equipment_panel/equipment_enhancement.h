#ifndef DESKTOP_EQUIPMENT_ENHANCEMENT_H
#define DESKTOP_EQUIPMENT_ENHANCEMENT_H

#include <algorithm>

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace desktop::equipment {

constexpr int MaxStoneLevel = 8;

// Season 50 rounds each refined attribute independently, before summing any gear.
// Keep the catalogue's base values intact when changing levels or swapping items.
constexpr int RefineBonus(int base, int level)
{
    return static_cast<int>((qint64(base) * level * (7 + 3 * level) + 1000) / 2000);
}

// Multipliers in units of 1/200. Levels 7 and 8 use (0.65 * level - 3.2) * 1.3.
constexpr int StoneCoefficient(int level)
{
    return level <= 6 ? 39 * level : 169 * level - 832;
}

constexpr int StoneBonus(int base, int level)
{
    return static_cast<int>(qint64(base) * StoneCoefficient(level) * 1355 / (200 * 27800));
}

struct ItemScore
{
    int base, refinement, stones;
    int Total() const { return base + refinement + stones; }
};

inline ItemScore Score(const QJsonObject &item)
{
    // JX3BOX quality and position weights, each scaled by ten.
    static const QHash<QString, int> weights{
        {"武器", 12}, {"投掷", 6}, {"上衣", 10}, {"帽子", 9}, {"项链", 5}, {"戒指", 5},
        {"腰带", 7}, {"腰坠", 5}, {"下装", 10}, {"鞋子", 7}, {"护腕", 7}
    };
    constexpr int quality[] = {0, 8, 14, 16, 18, 20};
    const int weight = weights.value(item.value("type").toString());
    const int base = (item.value("level").toInt() * quality[std::clamp(item.value("quality").toInt(), 0, 5)] * weight + 50) / 100;
    // For gear score the stone budget (8.8 * 32) is rounded once per item.
    qint64 sum = 0;
    for (const auto &stone : item.value("stone_levels").toArray()) sum += StoneCoefficient(stone.toInt());
    constexpr int divisor = 200 * 10 * 27800;
    const int stones = static_cast<int>((sum * 2816 * 1355 + divisor / 2) / divisor);
    return {base, RefineBonus(base, item.value("refine_level").toInt()), stones};
}

inline qsizetype ValueOffset(QStringView label)
{
    auto pos = label.size();
    while (pos && label.at(pos - 1).isDigit()) --pos;
    return pos;
}

inline int BaseValue(QStringView label)
{
    return label.sliced(ValueOffset(label)).toInt();
}

inline int AttributeBonus(const QJsonObject &attribute, int level)
{
    if (attribute.contains("refine_bonus")) return attribute.value("refine_bonus").toInt();
    if (!level || attribute.value("color") != "green") return 0;
    const auto type = attribute.value("type").toString();
    if (type == "atVitalityBase" || type == "atAgilityBase" || type == "atSpiritBase" || type == "atSpunkBase" ||
        type == "atStrengthBase" || type == "atStrainBase" || type == "atHasteBase" || type.endsWith("AttackPowerBase") ||
        type.endsWith("CriticalStrike") || type.endsWith("CriticalDamagePowerBase") || type.endsWith("Overcome") ||
        type.endsWith("OvercomeBase")) {
        return RefineBonus(attribute.value("value").toInt(), level);
    }
    return 0;
}

// Legacy detail cards may only contain a description. The playable catalogue
// always provides typed values, including the individual socket's base.
inline int SocketBase(const QJsonValue &hole)
{
    return hole.isObject() ? hole.toObject().value("value").toInt() : BaseValue(hole.toString());
}

inline QString SocketDescription(const QJsonValue &hole)
{
    return hole.isObject() ? hole.toObject().value("label").toString() : hole.toString();
}

inline QString SetKey(const QJsonObject &set)
{
    const int id = set.value("id").toInt();
    return id ? QString::number(id) : set.value("name").toString();
}

// A large enchant is attached to one actual item. Never infer it from quality
// or copy it to a different item occupying the same slot.
inline QStringList Enchants(const QString &slot)
{
    if (slot == "护腕") return {"昆吾·弦刃", "昆吾·弦刃·英雄"};
    if (slot == "鞋子") return {"刃凌", "刃凌·英雄"};
    if (slot == "腰带") return {"伤腰·不稳定增伤"};
    return {};
}

inline QString ActiveSkill(const QJsonObject &item)
{
    return item.value(item.value("legendary").toBool() ? "name" : "use").toString();
}

inline QString StoneIcon(int level)
{
    return QStringLiteral(":/desktop/equipment/stone_%1.png").arg(level);
}

inline QString SocketName(const QString &label)
{
    auto name = label.left(ValueOffset(label));
    if (name.endsWith(QStringLiteral("提高")) || name.endsWith(QStringLiteral("增加"))) name.chop(2);
    return name;
}

inline QString SocketLabel(const QJsonValue &hole, int level)
{
    const QString label = SocketDescription(hole);
    if (!level) return QStringLiteral("未镶嵌 · %1").arg(SocketName(label));
    const auto offset = ValueOffset(label);
    const int base = SocketBase(hole);
    if (!base) return label;
    return QStringLiteral("%1级 · %2%3").arg(level).arg(label.left(offset)).arg(StoneBonus(base, level));
}

// A candidate inherits the current slot's settings, limited to its own stars
// and holes. An empty slot starts unrefined with all sockets empty.
inline QJsonObject Candidate(QJsonObject item, const QJsonObject &equipped)
{
    if (item.isEmpty() || item.value("id") == equipped.value("id")) return equipped;
    const int maximum = std::max(0, item.value("max_refine").toInt());
    item.insert("refine_level", std::clamp(equipped.value("refine_level").toInt(), 0, maximum));
    const auto previous = equipped.value("stone_levels").toArray();
    const auto holes = item.value("diamonds").toArray().size();
    QJsonArray levels;
    for (qsizetype i = 0; i < holes; ++i) {
        levels.append(std::clamp(previous.at(i).toInt(), 0, MaxStoneLevel));
    }
    item.insert("stone_levels", levels);
    return item;
}

} // namespace desktop::equipment

#endif
