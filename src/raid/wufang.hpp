#pragma once

#include <algorithm>
#include <array>

#include "src/class/common/damage.hpp"

namespace JX3DPS::runtime::season50::arena::wufang {
inline constexpr char name[] = "乱暮浊茵阵·附伤（估算）";

// Skill 28947: round only the final base, never the intermediate bands.
// All 100 values checked against the public Formulator skill data.
inline constexpr auto bases = [] {
    std::array<int, 100> table{};
    double               value = 200;
    for (int i = 0; i < 100; ++i) {
        if (i) {
            value *= i < 20 ? 1.2 : i < 60 ? 1.1 : i < 80 ? 1.05 : 1.02;
        }
        table[i] = int(value + .5);
    }
    return table;
}();
static_assert(bases.front() == 200 && bases[45] == 76152 && bases.back() == 1140172);

// Rank selection is an estimate from the published 无方 DPS spreadsheet
// (伤害计算 AC96, 无方阵 O5), not a verified season-50 server formula.
// Use the source's snapshot at neutralization, without consuming a crit roll.
inline int rank(const DamageFactors &f)
{
    double expected  = .8 * f.attack * (1. + f.critical_chance / 10000. * (.75 + f.critical_power / 1024.));
    expected        *= f.mitigation / 1024. * (1. + f.damage / 1024.) * (1. + f.pve / 1024.);
    expected        *= f.strain / 1024. * (1. + f.fragile / 1024.) * (1. - .05 * (f.target_level - Level));
    const auto next  = std::upper_bound(bases.begin(), bases.end(), expected);
    return std::clamp(int(next - bases.begin()), 1, 100);
}

constexpr unsigned spread(int rank)
{
    return rank <= 10 ? 10 : rank <= 20 ? 15 : 20;
}

// The consuming member owns this separate noncritical poison hit. Do not
// inherit the triggering attack's coefficient, weapon, damage bonus or rolls.
inline value_t damage(int rank, unsigned extra, const DamageFactors &f)
{
    value_t amount = bases.at(rank - 1) + extra;
    amount         = amount * (1024 + f.damage) / 1024;
    amount         = amount * f.mitigation / 1024;
    amount         = amount * (100 - 5 * (f.target_level - Level)) / 100;
    amount         = amount * f.strain / 1024;
    amount         = amount * (1024 + f.pve) / 1024;
    amount         = amount * (1024 + f.fragile) / 1024;
    return amount * (1024 - f.target_resist) / 1024;
}
} // namespace JX3DPS::runtime::season50::arena::wufang
