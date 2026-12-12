#pragma once

#include <limits>
#include <stdexcept>

#include "src/global/types.h"

namespace JX3DPS::runtime {
struct SkillTotals
{
    value_t       damage = 0;
    std::uint64_t count = 0, hit = 0, critical = 0, insight = 0, miss = 0;

    void Add(value_t value, RollResult outcome)
    {
        if (value < 0 || damage > std::numeric_limits<value_t>::max() - value) {
            throw std::overflow_error("skill damage statistics overflow");
        }
        damage += value;
        ++count;
        hit      += outcome == RollResult::HIT;
        critical += outcome == RollResult::DOUBLE;
        insight  += outcome == RollResult::INSIGHT;
        miss     += outcome != RollResult::HIT && outcome != RollResult::DOUBLE && outcome != RollResult::INSIGHT;
    }

    void Merge(const SkillTotals &other)
    {
        if (damage > std::numeric_limits<value_t>::max() - other.damage) {
            throw std::overflow_error("skill damage statistics overflow");
        }
        damage   += other.damage;
        count    += other.count;
        hit      += other.hit;
        critical += other.critical;
        insight  += other.insight;
        miss     += other.miss;
    }
};

} // namespace JX3DPS::runtime
