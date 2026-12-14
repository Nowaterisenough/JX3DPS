#ifndef DESKTOP_EQUIPMENT_ATTRIBUTES_H
#define DESKTOP_EQUIPMENT_ATTRIBUTES_H

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>

#include "controls/equipment_panel/equipment_enhancement.h"
#include "runtime_catalog.h"

namespace desktop::equipment {

struct ActiveEffect
{
    QString name;
    QString summary;
    QString description;
    int icon;
};

struct EquippedPanel
{
    QJsonObject values;
    QMap<QString, ActiveEffect> effects;
    int gearScore = 0;
};

// These are the inputs shared by the numeric editor, JX3BOX import and equipment.
// Extra percentage modifiers and permanent buffs are applied afterwards.
inline constexpr const char *BaseKeys[] = {
    "attackBase", "attackClass", "weapon", "crit", "critPower", "overcomeBase", "strain", "haste", "importedMajor"
};

inline QString ItemEffect(const QJsonObject &item, const QString &event)
{
    return Text(rt::season50::ItemEffect(item.value("name").toString().toStdString(), event.toStdString()));
}

// Display the triggering condition in the compact list. The original tooltip
// keeps the complete item description, including duration and restrictions.
inline QString EffectSummary(const QString &event)
{
    static const QHash<QString, QString> summaries{
        {"gain_38934", "进战 · 会心与破防取高"},
        {"gain_38939", "命中 · 提高会心"},
        {"gain_38944", "命中 · 提高破防"},
        {"gain_38945", "进战 · 会心转无双"},
        {"gain_38946", "进战 · 破防转攻击"},
        {"gain_38950", "命中 · 暗器追加伤害"},
        {"gain_40788", "自身气血高于 75% · 追加伤害"},
        {"gain_40790", "进战 · 提高会心和破防"},
        {"gain_40791", "命中 · 会心与破防补低"},
        {"gain_40802", "气血比例高于目标 · 提高破防"},
        {"gain_40803", "气血比例高于目标 · 提高会心"},
        {"gain_41065", "进战 · 提高无双"},
        {"gain_42767", "命中 · 速·震持续伤害"},
        {"gain_46727", "命中 · 提高全攻击"},
        {"gain_4877", "命中 · 叠加水·灭虚"}
    };
    return summaries.value(event.section('_', 0, 1));
}

inline EquippedPanel CalculatePanel(Specialization spec, const QJsonObject &items)
{
    const auto info = Info(spec);
    const auto damage = Text(info.damage);
    // 天罗 uses poison attack/penetration and physical critical ratings.
    const auto critical = School(spec).raid.family == "天罗诡道" ? QStringLiteral("Physics") : damage;
    EquippedPanel result;
    QHash<QString, int> totals;
    QHash<QString, int> pieces;
    for (const auto &entry : items) {
        const auto item = entry.toObject();
        const QString name = item.value("name").toString();
        const int icon = item.value("icon_id").toInt();
        const auto skill = ActiveSkill(item);
        if (!skill.isEmpty()) {
            const auto key = item.value("legendary").toBool() ? QStringLiteral("橙武·%1品").arg(item.value("level").toInt())
                                                               : Text(rt::season50::WindPendant);
            const auto light = item.value("swords").toObject().value("light").toObject().value("name").toString();
            auto command = light.isEmpty() ? QStringLiteral("/use ") + skill
                                           : QStringLiteral("轻剑 %1 · 重剑 %2").arg(light, skill);
            if (skill == QStringLiteral("天羊盏")) command += QStringLiteral(" · 绊线附伤暂估 25%");
            const auto title = item.value("legendary").toBool() ? name + " · " + key : name;
            result.effects.insert(key, {title, command, command, icon});
        }
        const auto enchant = item.value("attached_enchant").toString();
        if (!enchant.isEmpty()) result.effects.insert(enchant, {enchant, name + QStringLiteral(" · 大附魔"), name, icon});
        result.gearScore += Score(item).Total();
        const int level = item.value("refine_level").toInt();
        for (const auto &value : item.value("attributes").toArray()) {
            const auto attr = value.toObject();
            if (attr.contains("event")) {
                const auto event = attr.value("event").toString();
                const auto effect = ItemEffect(item, event);
                if (!effect.isEmpty()) result.effects.insert(effect, {name, EffectSummary(event), attr.value("label").toString(), icon});
                continue;
            }
            totals[attr.value("type").toString()] += attr.value("value").toInt() + AttributeBonus(attr, level);
        }
        const auto swords = item.value("swords").toObject();
        if (!swords.isEmpty()) {
            totals["atMeleeWeaponDamageBase"] = swords.value("heavy").toObject().value("damage").toInt();
        } else {
            totals["atMeleeWeaponDamageRand"] += item.value("weapon_rand").toInt();
        }
        const auto holes = item.value("diamonds").toArray();
        const auto stones = item.value("stone_levels").toArray();
        for (qsizetype i = 0; i < holes.size(); ++i) {
            const auto hole = holes.at(i).toObject();
            totals[hole.value("type").toString()] += StoneBonus(hole.value("value").toInt(), stones.at(i).toInt());
        }

        // Different item tiers can share a set ID. Apply each threshold once.
        const auto set = item.value("set").toObject();
        if (set.isEmpty()) continue;
        const int count = ++pieces[SetKey(set)];
        const auto bonuses = set.value("bonuses").toObject().value(QString::number(count)).toArray();
        for (const auto &bonus : bonuses) {
            const auto attr = bonus.toObject();
            totals[attr.value("type").toString()] += attr.value("value").toInt();
        }
        if (count == set.value("recipe_pieces").toInt()) {
            const auto choice = Text(rt::season50::ClassSet);
            result.effects.insert(choice, {choice, QStringLiteral("套装 · 招式增伤"),
                                           set.value("attributes").toObject().value(QString::number(count)).toString(), icon});
        }
    }

    // Level 50 starts with 17 力道/元气 and 18 身法/根骨. Convert the combined
    // attributes only once, after each item's own enhancement rounding.
    const int strength = 17 + totals.value("atStrengthBase");
    const int agility = 18 + totals.value("atAgilityBase");
    const int spunk = 17 + totals.value("atSpunkBase");
    const int spirit = 18 + totals.value("atSpiritBase");
    const int power = damage == "Physics" ? strength : spunk;
    const int major = info.major == "力道" ? strength : info.major == "身法" ? agility : info.major == "元气" ? spunk : spirit;
    const auto rating = [&](const QString &school, const QString &suffix) {
        int total = totals.value("atAllType" + suffix);
        if (school == "Physics") return total + totals.value("atPhysics" + suffix);
        total += totals.value("atMagic" + suffix);
        if (school == "Solar" || school == "Lunar") total += totals.value("atSolarAndLunar" + suffix);
        return total + totals.value("at" + school + suffix);
    };
    result.values = {
        {"importedMajor", major},
        {"attackBase", rating(damage, "AttackPowerBase") + power * 195 / 1000},
        {"attackClass", major * info.attack_from_major / 1024},
        {"crit", rating(critical, "CriticalStrike") + (critical == "Physics" ? agility : spirit) / 4 +
                     major * info.crit_from_major / 1024},
        {"critPower", rating(critical, "CriticalDamagePowerBase")},
        {"overcomeBase", rating(damage, "OvercomeBase") + rating(damage, "Overcome") + power * 61 / 1000 +
                             major * info.overcome_from_major / 1024},
        {"weapon", totals.value("atMeleeWeaponDamageBase") + totals.value("atMeleeWeaponDamageRand") / 2},
        {"strain", totals.value("atStrainBase")},
        {"haste", totals.value("atHasteBase")}
    };
    return result;
}

} // namespace desktop::equipment

#endif
