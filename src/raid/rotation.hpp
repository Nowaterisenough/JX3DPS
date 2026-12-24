#pragma once

#include <climits>
#include <utility>

#include "src/class/common/runtime_rules.hpp"

#include "effects.hpp"

namespace JX3DPS::runtime::season50::arena {

// A fixed rotation has a fixed *order of hits*, never fixed rolls or
// outcomes. Keep the roll order shared by the solo and linked paths.
struct RollSpec
{
    value_t  base;
    unsigned range;
    bool     fixed, expected;

    static RollSpec From(const Book &book, const DamageIntent &h)
    {
        const auto &skill = book.hits[h.skill];
        if (skill.fixed_equipment_damage) {
            return { h.base, 0, true, false };
        }
        auto [base, spread] =
            skill.rank_base_spread.empty() ? std::pair{ skill.fixed, skill.spread } : skill.rank_base_spread.at(h.level - 1);
        return { base, unsigned(spread + 1), false, skill.expected_critical };
    }

    void roll(SplitMixRolls &random, int chance, DamageGrouping::Key &key) const
    {
        key.base     = base;
        key.critical = false;
        if (fixed) {
            return;
        }
        const auto draw = random.Next();
        key.critical    = !expected && int(draw % 10000) < chance;
        if (range > 1) {
            key.base += random.Next() % range;
        }
    }
};

// Tabulate the exact integer result for every possible (spread, crit)
// pair, with a per-actor budget. Each table belongs to one hit, including
// the original snapshot and the live factors at tick time.
struct DamageTable
{
    static constexpr unsigned limit = 65536;
    std::vector<value_t>      amounts;

    unsigned append(const Config &config, const RollSpec &roll, DamageGrouping::Key key, const std::vector<DamageFactors> &factors)
    {
        const auto  offset   = unsigned(amounts.size());
        const auto &snapshot = factors[key.snapshot_version];
        const auto &live     = factors[key.live_version];
        if (offset == limit || roll.range > (limit - offset) / 2) {
            return limit;
        }
        if (roll.fixed) {
            amounts.push_back(Damage(config, key, snapshot, live));
            return offset;
        }
        for (unsigned i = 0; i < roll.range; ++i) {
            key.base     = roll.base + i;
            key.critical = false;
            amounts.push_back(Damage(config, key, snapshot, live));
            key.critical = true;
            amounts.push_back(Damage(config, key, snapshot, live));
        }
        return offset;
    }
};

// Nothing external can change a baseline.
class SoloRotation
{
    struct Entry
    {
        unsigned offset, range;
        int      chance;
    };

    std::vector<Entry> hits;
    DamageTable        table;
    value_t            fixed = 0;

public:
    bool ready = false;

    template <class Sim>
    void learn(const Sim &sim)
    {
        const auto &rules = sim.GetRules();
        if (!rules.FixedRotation()) {
            return;
        }
        const auto &cfg     = rules.Data().config;
        const auto &factors = rules.Factors();
        // A large spread is cheaper to evaluate directly in the normal path.
        size_t      count   = 0;
        for (auto &h : sim.Log().Intents()) {
            const auto spec = RollSpec::From(*cfg.book, h);
            if (spec.range > (DamageTable::limit - count) / 2) {
                return;
            }
            count += spec.range * 2;
        }
        table.amounts.reserve(count);
        hits.reserve(sim.Log().Size());
        for (auto &h : sim.Log().Intents()) {
            const auto spec = RollSpec::From(*cfg.book, h);
            if (spec.fixed) {
                fixed += rules.Reduce(h);
                continue;
            }
            const auto &snapshot = factors[h.snapshot_version];
            const auto  offset   = table.append(cfg, spec, DamageGrouping::MakeKey(h), factors);
            hits.push_back({ offset, spec.range, spec.expected ? 0 : snapshot.critical_chance });
        }
        ready = true;
    }

    value_t run(uint64_t seed) const
    {
        SplitMixRolls random{ seed };
        value_t       total = fixed;
        for (const auto &h : hits) {
            const bool critical  = int(random.Next() % 10000) < h.chance;
            const auto index     = h.range > 1 ? random.Next() % h.range : 0;
            total               += table.amounts[h.offset + 2 * index + critical];
        }
        return total;
    }
};

struct Send
{
    int              from, k, duration, line;
    std::string_view skill;
    int              triggeredBy = 0;
    int              rank        = 0;
    value_t          bonus       = 0;
    int              delay       = 0;
};

// Read-only program for a deterministic action sequence. Snapshots are
// captured at application time and refreshed from the current recipients.
// Only casts/auras are recorded. Reactions to crits are recomputed in the
// same member order on every iteration.
struct LinkedRotation
{
    struct Frame
    {
        int      at;
        unsigned snapshots, hits, sends;
    };

    struct Hit
    {
        DamageGrouping::Key key;
        RollSpec            roll;
        unsigned            offset = DamageTable::limit;
    };

    bool                       recording = false, ready = false;
    std::vector<LocalSnapshot> snapshots;
    std::vector<DamageFactors> factors;
    std::vector<int>           variable;
    std::vector<Frame>         frames;
    std::vector<Hit>           hits;
    std::vector<Send>          sends;
    DamageTable                table;

    struct Cursor
    {
        SplitMixRolls              rng;
        unsigned                   frameIndex = 0, snapshotIndex = 0, hitIndex = 0, sendIndex = 0;
        std::vector<DamageFactors> updated;
        std::vector<uint64_t>      stamps;
        std::vector<uint8_t>       matches;

        void attach(const LinkedRotation &rotation)
        {
            if (rotation.variable.empty()) {
                return;
            }
            updated.resize(rotation.snapshots.size());
            matches.resize(rotation.snapshots.size());
            if (rotation.variable.size() <= 8) {
                stamps.assign(rotation.snapshots.size(), UINT64_MAX);
            }
        }

        void reset(uint64_t seed)
        {
            rng.Reset(seed);
            frameIndex = snapshotIndex = hitIndex = sendIndex = 0;
        }
    };

    void recordHits(const Book &book, const std::vector<DamageIntent> &intents)
    {
        for (const auto &h : intents) {
            hits.push_back({ DamageGrouping::MakeKey(h), RollSpec::From(book, h) });
        }
    }

    void recordFrame(int now, const std::vector<Send> &events, size_t begin)
    {
        for (auto i = begin; i < events.size(); ++i) {
            if (!events[i].triggeredBy) {
                sends.push_back(events[i]);
            }
        }
        const auto last = frames.empty() ? Frame{} : frames.back();
        if (last.snapshots != snapshots.size() || last.hits != hits.size() || last.sends != sends.size()) {
            frames.push_back({ now, unsigned(snapshots.size()), unsigned(hits.size()), unsigned(sends.size()) });
        }
    }

    void finish(const Rules &rules)
    {
        if (!rules.FixedRotation() || snapshots.size() != rules.Versions().size()) {
            *this = {};
            return;
        }
        recording = false;
        ready     = true;
    }

    void prepare(const Rules &rules)
    {
        factors      = rules.Factors();
        size_t count = 0;
        for (const auto &hit : hits) {
            count += hit.roll.fixed ? 1 : 2 * size_t(hit.roll.range);
            if (count >= DamageTable::limit) {
                count = DamageTable::limit;
                break;
            }
        }
        table.amounts.reserve(count);
        for (auto &hit : hits) {
            hit.offset = table.append(rules.Data().config, hit.roll, hit.key, factors);
        }
        if (variable.empty()) {
            std::vector<LocalSnapshot>().swap(snapshots);
        }
    }

    // Each entry corresponds to exactly one actor, effect type and frame.
    // Pack at most eight variable layers (0..100) losslessly. A larger set
    // bypasses the cache. Durations are evaluated before looking up a key.
    template <class Actor>
    uint64_t stamp(const Actor &actor, int now) const
    {
        uint64_t key = 0;
        for (int k : variable) {
            int layers = 0;
            if (actor.has(k, now)) {
                int next = INT_MAX;
                layers   = k == Gu ? actor.guard(now, next).layers : actor.buff[k].layers;
            }
            key = (key << 8) | unsigned(layers);
        }
        return key;
    }

    template <class Actor>
    int execute(Actor &actor, Cursor &cursor, std::vector<Send> &queue, int now, int ticks) const
    {
        auto &[rng, frameIndex, snapshotIndex, hitIndex, sendIndex, updated, stamps, matches] = cursor;
        if (frameIndex == frames.size()) {
            return ticks;
        }
        const auto &f = frames[frameIndex];
        if (now < f.at) {
            return f.at;
        }
        const auto &config = actor.live->config;
        while (sendIndex < f.sends) {
            queue.push_back(sends[sendIndex++]);
        }
        if (!variable.empty() && snapshotIndex < f.snapshots) {
            const auto key = stamps.empty() ? 0 : stamp(actor, now);
            for (; snapshotIndex < f.snapshots; ++snapshotIndex) {
                if (!stamps.empty() && std::exchange(stamps[snapshotIndex], key) == key) {
                    continue;
                }
                const auto &snapshot = snapshots[snapshotIndex];
                auto        stats    = snapshot.stats;
                actor.Apply(snapshot.frame, snapshot.physical, stats);
                updated[snapshotIndex] = PrepareDamageFactors(config, stats);
                matches[snapshotIndex] = updated[snapshotIndex] == factors[snapshotIndex];
            }
        }
        const auto &values = variable.empty() ? factors : updated;
        for (; hitIndex < f.hits; ++hitIndex) {
            const auto &h        = hits[hitIndex];
            auto        k        = h.key;
            const auto &snapshot = values[k.snapshot_version];
            h.roll.roll(rng, snapshot.critical_chance, k);
            const bool cached   = h.offset != DamageTable::limit &&
                                  (variable.empty() || (matches[k.snapshot_version] && matches[k.live_version]));
            const auto damage   = cached ? table.amounts[h.offset + 2 * (k.base - h.roll.base) + k.critical]
                                         : Damage(config, k, snapshot, values[k.live_version]);
            const auto outcome  = k.critical ? RollResult::DOUBLE : RollResult::HIT;
            actor.total        += damage;
            actor.skills[k.skill].Add(damage, outcome);
            if (actor.criticalOwner || actor.mask[MoWen]) {
                DamageIntent intent{};
                intent.skill   = k.skill;
                intent.outcome = outcome;
                actor.hit(now, intent);
            }
        }
        return ++frameIndex == frames.size() ? ticks : frames[frameIndex].at;
    }
};

} // namespace JX3DPS::runtime::season50::arena
