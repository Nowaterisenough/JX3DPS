#pragma once
#include <cmath>

#include "src/core/runtime/attack_coefficient.hpp"
#include "src/core/runtime/damage_log.hpp"

#include "book.hpp"

namespace JX3DPS::runtime::season50 {
constexpr int Level = 50;

constexpr int RatingScale(int level)
{
    return 33 * level - 660;
}

inline int Rating(value_t value, double divisor)
{
    return static_cast<int>(value * 1024. / (RatingScale(Level) * divisor));
}

inline int CriticalBasisPoints(const Attributes &a)
{
    return static_cast<int>(a.crit * 10000. / (9.609 * RatingScale(Level))) + a.crit_basis_points;
}

// Keep the grouping key and the reducer's inputs identical. This ruleset reads no
// event times, random keys or target IDs once snapshot and live versions are known.
struct DamageGrouping
{
    struct Key
    {
        value_t       base;
        std::uint32_t snapshot_version, live_version;
        Slot          skill;
        std::uint16_t level, sub;
        bool          critical;

        bool operator==(const Key &) const = default;
    };

    static constexpr Key MakeKey(const DamageIntent &hit)
    {
        return { hit.base, hit.snapshot_version, hit.live_version, hit.skill, hit.level, hit.sub,
                 hit.outcome == RollResult::DOUBLE };
    }

    static constexpr std::size_t Hash(const Key &hit)
    {
        // Multiply the three independent words by odd constants and take the high bits.
        // GroupedDamageStatistics still compares the complete key on collisions.
        const auto versions = (std::uint64_t{hit.snapshot_version} << 32) | hit.live_version;
        const auto action = (std::uint64_t{hit.skill} << 48) | (std::uint64_t{hit.level} << 32) |
                            (std::uint64_t{hit.sub} << 16) | hit.critical;
        const auto mixed = static_cast<std::uint64_t>(hit.base) * 0x9e3779b97f4a7c15ULL +
                           versions * 0xbf58476d1ce4e5b9ULL + action * 0x94d049bb133111ebULL;
        return static_cast<std::size_t>(mixed >> 32);
    }
};

// Derived once per distinct Stats value and configuration. A DOT may take its
// attack from an older snapshot while using the current target's mitigation.
struct DamageFactors
{
    value_t attack;
    int     mitigation, critical_power, strain;
    int     channel_override, damage, pve, fragile, final_damage;
    int     critical_chance;
    int     target_level;
};

inline DamageFactors PrepareDamageFactors(const Config &cfg, const Stats &stats)
{
    const auto &a = cfg.attributes;
    const auto &t = stats.target_index ? cfg.encounter.targets[stats.target_index].initial : cfg.target;
    const auto attack = (a.attack_base + stats.attack_flat) * (1024 + stats.attack) / 1024 + a.attack_by_class + stats.class_attack_flat;
    const auto flat_shield = std::max(0, t.shield + stats.shield_flat);
    const auto base_shield = flat_shield * (1024 + stats.target_shield_percent) / 1024;
    const auto shield = base_shield - base_shield * std::clamp(stats.ignore, 0, 1024) / 1024;
    const auto reduction = static_cast<int>(shield * 1024. / (shield + 10.912 * RatingScale(t.level)));
    const int overcome = 1024 + Rating((a.overcome + stats.overcome_flat) * (1024 + stats.overcome) / 1024, 10.483);
    const int power = std::min(1280, Rating(a.crit_power, 3.54) + stats.power) + stats.uncapped_power;
    const int strain = 1024 + Rating((a.strain + stats.strain_flat) * (1024 + stats.strain_rating) / 1024, 7.117) + stats.strain;
    return { attack, overcome - overcome * reduction / 1024, power, strain,
             stats.channel_override, stats.damage, stats.pve, stats.fragile + t.vulnerable - cfg.target.vulnerable, stats.final_damage,
             std::clamp(CriticalBasisPoints(a) + stats.critical, 0, 10000), t.level };
}

// Preserve every per-hit integer division, including both separate critical terms.
inline value_t Damage(const Config &cfg, const DamageGrouping::Key &hit, const DamageFactors &buffs, const DamageFactors &live)
{
    const auto &skill = cfg.book->hits[hit.skill];
    const auto &a     = cfg.attributes;
    if (skill.fixed_equipment_damage) {
        const auto level_adjusted = hit.base * (100 - 5 * (live.target_level - Level)) / 100;
        return level_adjusted * (1024 + live.fragile) / 1024;
    }
    const double divisor = skill.physical ? 89.92 : 97.04;
    const int channel = buffs.channel_override >= 0 ? buffs.channel_override : skill.Channel(hit.level);
    const double coefficient = skill.ticks ? DotAttackCoefficient(channel, skill.ticks, skill.interval, divisor)
                                          : DirectAttackCoefficient(channel, divisor);
    const auto attack = buffs.attack * skill.inherited_attack_bp / 10000;
    const auto weapon = skill.light_weapon ? a.weapon - a.light_weapon_gap : a.weapon;
    value_t raw = hit.base + static_cast<value_t>(attack * coefficient) + weapon * skill.weapon / 1024;
    raw = raw * (1024 + buffs.damage) / 1024 * hit.sub;
    raw = raw * live.mitigation / 1024;
    if (skill.expected_critical) {
        // 无质段将会心率 × (会效 - 1) 计入伤害，保留后续等级、无双及非侠士乘区的截断。
        raw += raw * (768 + buffs.critical_power) * buffs.critical_chance / (1024 * 10000);
    } else if (hit.critical) {
        raw = raw * 7 / 4 + raw * buffs.critical_power / 1024;
    }
    raw = raw * (100 - 5 * (live.target_level - Level)) / 100;
    raw = raw * buffs.strain / 1024;
    raw = raw * (1024 + buffs.pve) / 1024;
    return raw * (1024 + live.fragile) / 1024 * (1024 + buffs.final_damage) / 1024;
}

inline value_t Damage(const Config &cfg, const DamageIntent &hit, const Stats &buffs, const Stats &live)
{
    return Damage(cfg, DamageGrouping::MakeKey(hit), PrepareDamageFactors(cfg, buffs), PrepareDamageFactors(cfg, live));
}

inline void Add(Stats &to, const Stats &from)
{
    to.attack             += from.attack;
    to.critical           += from.critical;
    to.power              += from.power;
    to.damage             += from.damage;
    to.pve                += from.pve;
    to.ignore             += from.ignore;
    to.strain             += from.strain;
    to.fragile            += from.fragile;
    to.overcome           += from.overcome;
    to.strain_rating      += from.strain_rating;
    to.shield_flat        += from.shield_flat;
    to.target_shield_percent += from.target_shield_percent;
    if (from.channel_override >= 0) to.channel_override = from.channel_override;
    to.uncapped_power     += from.uncapped_power;
    to.final_damage       += from.final_damage;
    to.overcome_flat      += from.overcome_flat;
    to.attack_flat        += from.attack_flat;
    to.class_attack_flat  += from.class_attack_flat;
    to.strain_flat        += from.strain_flat;
}
} // namespace JX3DPS::runtime::season50
