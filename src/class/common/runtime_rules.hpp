#pragma once

#include <bit>
#include <queue>
#include <type_traits>
#include <utility>

#include "src/core/runtime/combat_rolls.hpp"
#include "src/core/runtime/simulation.hpp"

#include "damage.hpp"
#include "encounter.hpp"

namespace JX3DPS::runtime::season50 {

// A raid owns one receiver per actor. A solo fight keeps using its configured
// windows, including all existing snapshot and live-damage rules.
struct LiveTeam
{
    virtual void Apply(tick_t now, bool physical, Stats &stats) const = 0;
    virtual int PollenAge(tick_t now) const = 0;
    virtual bool InMist(tick_t) const { return false; }
    virtual int TakeDirectCrit(tick_t, Slot) const { return 0; }
    virtual bool Rooted(tick_t) const { return false; }
protected:
    ~LiveTeam() = default;
};

// Single-target batch compilation. A timestamp belongs to a snapshot
// occurrence, not to an interned value: identical local stats at two times
// can see different raid effects, especially when a DOT is refreshed.
struct LocalSnapshot
{
    tick_t frame;
    bool physical;
    Stats stats;
};

class Rules
{
    std::vector<LocalSnapshot> *next_capture_ = nullptr;
    std::vector<LocalSnapshot> *capture_ = nullptr;
    bool variable_rotation_ = false;

    // Any random draw other than the strike roll and base spread can
    // influence the action stream. The full simulator remains authoritative.
    uint64_t DecisionRoll()
    {
        variable_rotation_ = true;
        return rng_.Next();
    }

    const LiveTeam *team_ = nullptr;
    using Timer = DeadlineQueue::TimerId;

    struct AuraTimers
    {
        Timer    expiry, tick;
        unsigned snapshot   = 0;
        int      remaining  = 0;
        int      newest     = -1;
        tick_t   last_pulse = 0;
        int      interval_remainder = 0;
        tick_t   placed_frame = 0;
        Slot     placed_target = INVALID_SLOT;
        double   placed_at = 0.; // Target position along the encounter's distance axis at application.
        std::vector<tick_t> pending_pulses{};
    };

    Preparation             data_;
    SplitMixRolls           rng_;
    TargetTimeline          timeline_;
    std::vector<Timer>      cooldown_, regeneration_;
    std::vector<tick_t>     recharge_at_;
    std::vector<std::vector<tick_t>> queued_charge_times_;
    std::vector<AuraTimers> timers_;
    std::array<Timer, 8>    gcd_;
    Timer                   cast_, delayed_timer_;
    bool                    manual_attack_ = false;

    struct Deferred
    {
        tick_t   frame;
        unsigned sequence;
        Slot     effect;
        int      rank = 1;
        Slot     target = 0;
        double   placement = 0.;
        bool     locked = false;

        bool operator>(const Deferred &r) const { return frame != r.frame ? frame > r.frame : sequence > r.sequence; }
    };

    std::priority_queue<Deferred, std::vector<Deferred>, std::greater<Deferred>> delayed_;
    unsigned                                                                     delay_sequence_ = 0;
    // A return into range must not revive delayed shots from a broken pursuit.
    std::array<unsigned, MaxEncounterTargets> cancelled_before_{};
    std::vector<unsigned>                                                        combo_;
    std::vector<tick_t>                                                          combo_until_;
    std::vector<Stats>                                                           versions_;
    std::vector<DamageFactors>                                                   factors_;
    std::vector<unsigned>                                                        version_slots_;
    std::vector<unsigned>                                                        last_snapshot_;
    Slot                                                                         pending_       = INVALID_SLOT;
    tick_t                                                                       pulse_spacing_ = 0;
    std::array<tick_t, 9>                                                        distinct_until_{};
    tick_t channel_start_ = 0, channel_duration_ = 0;
    int    channel_pulses_    = 0;
    int    pulses_left_       = 0;
    int    channel_steps_     = 0;
    bool   last_critical_     = false;
    bool   captured_          = false;
    bool   empowered_channel_ = false;
    int    completed_pulses_ = 0;
    tick_t finish_cd_         = 0;
    tick_t deferred_swing_due_ = -1;
    tick_t wrist_ready_ = 0, shoe_ready_ = 0, belt_ready_ = 0;
    tick_t bracer_ready_ = 0, adaptive_ready_ = 0, trinket_ready_ = 0;
    tick_t speed_dot_ready_ = 0, trial_shoe_ready_ = 0;
    tick_t pollen_ready_ = 0, mist_ready_ = 0;
    int pollen_window_ = -1, pollen_hits_ = 0;

    const Book &book() const { return *data_->config.book; }

    // Keep player resources, cooldowns and self auras on the actor. Only the
    // target arrays and their timers follow a target change.
    struct TargetState
    {
        std::vector<tick_t> expires, ticks;
        std::vector<int> stacks;
        std::vector<AuraTimers> timers;
        double life{}, distance{};
    };
    std::vector<TargetState> targets_;
    Slot active_ = 0;
    double pulse_origin_ = -1.;
    double cast_origin_ = 0.;
    Slot cast_target_ = 0;
    std::uint32_t channel_recipients_ = 0;
    Timer switchTimer_{};
    size_t nextSwitch_ = 0;
    std::vector<std::pair<Timer, tick_t>> changes_;

    void Select(State &s, Slot index)
    {
        if (active_ == index) return;
        auto swap = [&](TargetState &target) {
            s.target_buff_stacks.swap(target.stacks);
            s.target_buff_expires_at.swap(target.expires);
            s.target_buff_tick_at.swap(target.ticks);
            std::swap(s.target_life, target.life);
            std::swap(s.target_distance, target.distance);
            for (Slot i = 0; i < timers_.size(); ++i)
                if (book().auras[i].target) std::swap(timers_[i], target.timers[i]);
        };
        swap(targets_[active_]);
        swap(targets_[index]);
        s.target_index = active_ = index;
    }

    bool Present(tick_t now) const
    {
        if (targets_.empty()) return true;
        const auto &track = data_->config.encounter.targets[active_];
        return now >= track.enter && now < track.leave;
    }

    template<class E>
    void SetupTargets(E &e)
    {
        const auto &tracks = data_->config.encounter.targets;
        if (tracks.empty()) return;
        targets_.resize(tracks.size());
        for (Slot i = 0; i < tracks.size(); ++i) {
            auto &target = targets_[i];
            target.stacks.resize(timers_.size());
            target.expires.resize(timers_.size());
            target.ticks.resize(timers_.size());
            target.timers.resize(timers_.size());
            if (i) {
                for (Slot slot = 0; slot < timers_.size(); ++slot) {
                    if (!book().auras[slot].target) continue;
                    target.timers[slot] = {e.Timers().Create({TimerKind::BUFF_DURATION, slot, true, i}, 20),
                                           e.Timers().Create({TimerKind::BUFF_INTERVAL, slot, true, i}, 10)};
                }
            }
            // A linked target can leave while a different enemy is selected.
            if (book().tether != INVALID_SLOT && tracks[i].leave > 0) {
                const auto end = static_cast<Slot>(tracks[i].events.size());
                changes_.emplace_back(e.Timers().Create({TimerKind::TARGET_CHANGE, end, true, i}), tracks[i].leave);
            }
            for (Slot j = 0; j < tracks[i].events.size(); ++j)
                changes_.emplace_back(e.Timers().Create({TimerKind::TARGET_CHANGE, j, true, i}), tracks[i].events[j].frame);
        }
        switchTimer_ = e.Timers().Create({TimerKind::TARGET_CHANGE, INVALID_SLOT, true}, 1);
    }

    template<class E>
    void ResetTargets(E &e)
    {
        auto &s = e.MutableState();
        const auto &plan = data_->config.encounter;
        // State::Reset already emptied the active arrays. Restore ownership
        // of all registered timer IDs before reusing a simulation.
        Select(s, 0);
        for (size_t i = 0; i < targets_.size(); ++i) {
            auto &target = targets_[i];
            std::ranges::fill(target.stacks, 0);
            std::ranges::fill(target.expires, 0);
            std::ranges::fill(target.ticks, 0);
            for (auto &timer : target.timers) timer = {timer.expiry, timer.tick};
            target.life = plan.targets[i].initial.life;
            target.distance = plan.targets[i].initial.distance;
        }
        std::ranges::fill(s.target_buff_stacks, 0);
        std::ranges::fill(s.target_buff_tick_at, 0);
        std::ranges::fill(s.target_buff_expires_at, 0);
        s.target_life = plan.targets.front().initial.life;
        s.target_distance = plan.targets.front().initial.distance;
        Select(s, static_cast<Slot>(plan.switches.front().index));
        s.target_index = active_;
        nextSwitch_ = 1;
        if (nextSwitch_ < plan.switches.size()) e.Timers().ArmAt(switchTimer_, plan.switches[nextSwitch_].frame);
        for (auto [timer, frame] : changes_) e.Timers().ArmAt(timer, frame);
        e.Log().background_target = false;
    }

    template<class E>
    void ChangeTarget(E &e, TimerHandle h)
    {
        auto &s = e.MutableState();
        const auto &plan = data_->config.encounter;
        if (h.slot != INVALID_SLOT) {
            if (h.slot == plan.targets[h.owner].events.size()) return; // Leave event, no movement.
            const auto &event = plan.targets[h.owner].events[h.slot];
            if (h.owner != active_) {
                auto &target = targets_[h.owner];
                if (event.life_basis_points) target.life = *event.life_basis_points / 10000.;
                if (event.distance_hundredths) target.distance = *event.distance_hundredths / 100.;
                return;
            }
            if (event.life_basis_points) s.target_life = *event.life_basis_points / 10000.;
            if (event.distance_hundredths) s.target_distance = *event.distance_hundredths / 100.;
        } else {
            const auto previous = active_;
            Select(s, static_cast<Slot>(plan.switches[nextSwitch_++].index));
            if (nextSwitch_ < plan.switches.size()) e.Timers().ArmAt(switchTimer_, plan.switches[nextSwitch_].frame);
            if (previous == active_) return;
            e.Log().RecordTarget(s.now, MutationKind::TARGET_INDEX, active_);
            // Rebuild the visible debuffs without emitting a removal for every unused aura.
            for (Slot i = 0; i < timers_.size(); ++i)
                if (book().auras[i].target && (targets_[previous].stacks[i] || s.target_buff_stacks[i]))
                    e.Log().RecordBuff(s.now, true, i, s.target_buff_expires_at[i], s.target_buff_tick_at[i], s.target_buff_stacks[i]);
        }
        e.Log().RecordTarget(s.now, MutationKind::TARGET_LIFE, int(std::lround(s.target_life * 10000)));
        e.Log().RecordTarget(s.now, MutationKind::TARGET_DISTANCE, int(std::lround(s.target_distance * 100)));
    }


    tick_t Hasted(tick_t frames) const { return frames ? std::max(1, static_cast<int>(frames / data_->haste)) : 0; }

    double TargetDistance(const State &s, Slot origin) const
    {
        if (origin == INVALID_SLOT || !Stacks(s, origin)) return s.target_distance;
        return std::abs(s.target_distance - timers_[origin].placed_at);
    }

    tick_t ChannelOffset(const Action &a, int count) const
    {
        if (!a.distribute_pulses && a.channel_buff == INVALID_SLOT)
            return channel_duration_ * count / channel_pulses_;
        const int remainder = channel_duration_ % channel_pulses_;
        const int extra = a.later_remainder ? std::max(0, count - (channel_pulses_ - remainder)) : std::min(count, remainder);
        return count * (channel_duration_ / channel_pulses_) + extra;
    }

    tick_t StanceTime(const State &s, tick_t frames) const
    {
        if (book().enhanced_haste_stance != INVALID_SLOT && Stacks(s, book().enhanced_haste_stance))
            return frames ? std::max(1, static_cast<int>(frames / (data_->haste + book().enhanced_haste / 1024.))) : 0;
        if (book().haste_stance == INVALID_SLOT || !Stacks(s, book().haste_stance)) {
            return Hasted(frames);
        }
        return frames ? std::max(1, static_cast<int>(frames / (data_->haste + data_->stance_haste / 1024.))) : 0;
    }

    tick_t PulseInterval(const State &s, Slot slot) const
    {
        const auto &a    = book().auras[slot];
        const auto  base = data_->base_intervals[slot];
        return (a.stance_timing ? StanceTime(s, base) : a.hasted ? Hasted(base) : base) + a.interval_padding;
    }

    static int &ResourceAt(State &s, Slot i)
    {
        if (i == 0) {
            return s.qidian;
        }
        if (i == 1) {
            return s.energy;
        }
        return s.rage;
    }

    int Stacks(const State &s, Slot b) const
    {
        return book().auras[b].target ? s.TargetStacks(b) : s.self_buff_stacks[b];
    }

    // Stats is an integer-only value type. Hash words, never padding, and
    // compare the entire value on a collision. Zero means an empty slot.
    std::size_t VersionSlot(const Stats &stats) const
    {
        static_assert(std::has_unique_object_representations_v<Stats>);
        using Words = std::array<std::uint32_t, sizeof(Stats) / sizeof(std::uint32_t)>;
        // Independent products allow vectorization, unlike a serial rolling hash.
        static constexpr auto weights = [] consteval {
            Words result{};
            std::uint32_t seed = 0x9e3779b9u;
            for (auto &weight : result) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                weight = seed | 1u;
            }
            return result;
        }();
        const auto words = std::bit_cast<Words>(stats);
        std::uint32_t hash = 0;
        for (std::size_t i = 0; i < words.size(); ++i) hash += words[i] * weights[i];
        const auto mask = version_slots_.size() - 1;
        auto slot = (hash ^ (hash >> 16)) & mask;
        while (version_slots_[slot] && versions_[version_slots_[slot] - 1] != stats) {
            slot = (slot + 1) & mask;
        }
        return slot;
    }

    unsigned Version(const Stats &stats)
    {
        // Rebuild only the index. Snapshot IDs in hits and active DOTs are
        // insertion offsets in versions_ and must never move during a fight.
        if (versions_.size() >= version_slots_.size() * 3 / 4) {
            version_slots_.assign(version_slots_.size() * 2, 0);
            for (unsigned i = 0; i < versions_.size(); ++i) {
                version_slots_[VersionSlot(versions_[i])] = i + 1;
            }
        }
        const auto slot = VersionSlot(stats);
        if (version_slots_[slot]) return version_slots_[slot] - 1;
        versions_.push_back(stats);
        factors_.push_back(PrepareDamageFactors(data_->config, stats));
        version_slots_[slot] = static_cast<unsigned>(versions_.size());
        return version_slots_[slot] - 1;
    }

    int EquipmentCritRating(const State &s) const
    {
        const auto active = [&](Slot aura) { return aura != INVALID_SLOT && Stacks(s, aura); };
        return (active(data_->ring_crit) ? data_->ring_crit_amount : 0) + (active(data_->adaptive_crit) ? 595 : 0) +
               (active(data_->shoe_crit) ? 974 : 0);
    }

    int EquipmentCritBonus(int extra) const
    {
        if (!extra) return 0;
        const auto base = data_->config.attributes.crit;
        const auto rate = [](value_t rating) { return static_cast<int>(rating * 10000. / (9.609 * 990)); };
        return rate(base + extra) - rate(base);
    }

    void ApplyGearAndRaidStats(const State &s, Slot effect, Stats &stats) const
    {
        const bool physical = book().hits[effect].physical;
        if (data_->config.raid_full) {
            const auto &custom = data_->config.encounter.windows;
            if (std::ranges::find(custom, TeamEffect::JieHuo, &TeamWindow::effect) == custom.end()) stats.fragile += 21;
            if (physical) {
                if (std::ranges::find(custom, TeamEffect::JingFeng, &TeamWindow::effect) == custom.end()) stats.shield_flat -= 372;
                stats.target_shield_percent -= 51;
            } else stats.target_shield_percent -= 154;
        }
        if (!team_ && !data_->team_windows.empty())
            ApplyTeamWindows(data_->team_windows, s.now, physical, data_->raid_hanxiao_stacks, stats);
        if (data_->legendary_strain_per_stack) stats.strain_flat += data_->legendary_strain_per_stack * Stacks(s, book().legendary_strain);
        const auto active = [&](Slot aura) { return aura != INVALID_SLOT && Stacks(s, aura); };
        const int extra = EquipmentCritRating(s);
        stats.critical_rating_bonus += extra;
        stats.critical += EquipmentCritBonus(extra);
        if (active(data_->ring_overcome)) stats.overcome_flat += data_->ring_overcome_amount;
        if (active(data_->adaptive_overcome)) stats.overcome_flat += 595;
        if (active(data_->shoe_overcome)) stats.overcome_flat += 974;
        if (active(data_->attack_trinket)) stats.attack_flat += data_->attack_trinket_amount;
        if (data_->water != INVALID_SLOT) {
            stats.attack_flat += 22 * Stacks(s, data_->water);
        }
    }

    unsigned Snapshot(const State &s, Slot effect, int rank = 1, int damage_bonus = 0)
    {
        auto &last = last_snapshot_[effect];
        if (!data_->has_gear_or_raid_effects && data_->modifiers[effect].empty()) {
            if (damage_bonus) {
                auto stats = data_->passive[effect];
                stats.damage += damage_bonus;
                return Version(stats);
            }
            if (last >= versions_.size()) last = Version(data_->passive[effect]);
            return last;
        }
        auto stats = data_->passive[effect];
        stats.damage += damage_bonus;
        stats.target_index = active_;
        if (data_->has_gear_or_raid_effects) ApplyGearAndRaidStats(s, effect, stats);
        for (const auto &m : data_->modifiers[effect]) {
            if (m.requires_root && (!team_ || !team_->Rooted(s.now))) continue;
            if (m.max_distance && s.target_distance > m.max_distance) continue;
            if (m.target_life_below && s.target_life * 10000 >= m.target_life_below) continue;
            if (m.resource != INVALID_SLOT) {
                const int value = m.resource == 0 ? s.qidian : m.resource == 1 ? s.energy : s.rage;
                if (value < m.low || value > m.high) continue;
            } else if (m.aura != INVALID_SLOT) {
                const auto stacks = Stacks(s, m.aura);
                if (!stacks || (m.stacks && stacks != m.stacks)) continue;
            }
            Add(stats, m.stats);
            if (m.channel_scale != 1.) {
                const int channel = stats.channel_override >= 0 ? stats.channel_override : book().hits[effect].Channel(rank);
                stats.channel_override = static_cast<int>(channel * m.channel_scale);
            }
        }
        // Apply the live team to the same fully local stats in normal and replay paths.
        if (team_) {
            const bool physical = book().hits[effect].physical;
            if (capture_) capture_->push_back({s.now, physical, stats});
            team_->Apply(s.now, physical, stats);
        }
        if (capture_) {
            versions_.push_back(stats);
            factors_.push_back(PrepareDamageFactors(data_->config, stats));
            return static_cast<unsigned>(versions_.size() - 1);
        }
        if (last < versions_.size() && versions_[last] == stats) return last;
        last = Version(stats);
        return last;
    }

    template <class E>
    void EquipmentHit(E &e, Slot slot, int base_override = -1)
    {
        if (!Present(e.GetState().now)) return;
        if (!data_->pre_damage[slot].empty()) Apply(e, slot, data_->pre_damage[slot]);
        const auto version = Snapshot(e.GetState(), slot);
        const auto base = base_override >= 0 ? base_override : book().hits[slot].fixed;
        e.Log().Record(e.GetState().now, slot, active_, 1, 0, base, 0, RollResult::HIT, slot, 0, 1, version, version);
        if (!data_->post_damage[slot].empty()) {
            const bool prior = last_critical_;
            last_critical_ = false;
            Apply(e, slot, data_->post_damage[slot]);
            last_critical_ = prior;
        }
    }

    template <class E>
    void TriggerEquipment(E &e, bool periodic, bool critical, int overcome_percent)
    {
        const auto now = e.GetState().now;
        const auto &s = e.GetState();
        if (team_ && now >= mist_ready_ && data_->raid_mist != INVALID_SLOT && team_->InMist(now)) {
            mist_ready_ = now + 32; // 20857 是角色的破隐限制，不能由第二名灵素绕过。
            // 持续伤害可以先于同帧的下一条宏执行，破隐时同步清除个人可见状态。
            if (data_->mist_alias != INVALID_SLOT) {
                auto &actor = e.MutableState();
                actor.self_buff_stacks[data_->mist_alias] = 0;
                actor.self_buff_expires_at[data_->mist_alias] = 0;
            }
            const bool primary_critical = last_critical_;
            Strike(e, data_->raid_mist);
            last_critical_ = primary_critical;
        }
        const int pollen = data_->raid_pollen == INVALID_SLOT ? -1 :
                           team_ ? team_->PollenAge(now) : TeamAge(data_->team_windows, TeamEffect::Pollen, now);
        if (pollen >= 0 && now >= pollen_ready_) {
            if (pollen_window_ != now - pollen) {
                pollen_window_ = now - pollen;
                pollen_hits_ = 0;
            }
            if (pollen_hits_ < 12) {
                ++pollen_hits_;
                pollen_ready_ = now + 16;
                EquipmentHit(e, data_->raid_pollen, data_->raid_pollen_damage);
            }
        }
        if (data_->bracer_hit != INVALID_SLOT && now >= bracer_ready_ && s.life > .75) {
            bracer_ready_ = now + 160;
            EquipmentHit(e, data_->bracer_hit);
        }
        if (s.target_life < s.life) {
            if (data_->ring_overcome != INVALID_SLOT) SetAura(e, data_->ring_overcome, 1);
            if (data_->ring_crit != INVALID_SLOT) SetAura(e, data_->ring_crit, 1);
        }
        const Slot shoe = data_->shoe_crit != INVALID_SLOT ? data_->shoe_crit : data_->shoe_overcome;
        if (shoe != INVALID_SLOT && now >= trial_shoe_ready_) {
            trial_shoe_ready_ = now + 320;
            SetAura(e, shoe, 1);
        }
        if (data_->adaptive_crit != INVALID_SLOT && now >= adaptive_ready_) {
            adaptive_ready_ = now + 320;
            const auto &a = data_->config.attributes;
            const auto rating = [&](Slot slot, int value) { return slot != INVALID_SLOT ? value * Stacks(s, slot) : 0; };
            const auto crit = a.crit + rating(data_->ring_crit, data_->ring_crit_amount) + rating(data_->shoe_crit, 974);
            const auto overcome = (a.overcome + rating(data_->ring_overcome, data_->ring_overcome_amount) + rating(data_->shoe_overcome, 974)) * (1024 + overcome_percent) / 1024;
            SetAura(e, crit < overcome ? data_->adaptive_crit : data_->adaptive_overcome, 1);
        }
        if (data_->attack_trinket != INVALID_SLOT && now >= trinket_ready_) {
            trinket_ready_ = now + 320;
            SetAura(e, data_->attack_trinket, 1, data_->attack_trinket_duration);
        }
        if (data_->trinket_hit != INVALID_SLOT && now >= trinket_ready_) {
            trinket_ready_ = now + 160;
            EquipmentHit(e, data_->trinket_hit);
        }
        if (data_->speed_dot != INVALID_SLOT && now >= speed_dot_ready_) {
            speed_dot_ready_ = now + 640;
            SetAura(e, data_->speed_dot, 1);
        }
        if (data_->legendary_strain_per_stack) SetAura(e, book().legendary_strain, 1);
        if (!periodic && data_->water != INVALID_SLOT) {
            SetAura(e, data_->water, 1);
        }
        if (!periodic && data_->wrist_proc != INVALID_SLOT && now >= wrist_ready_ && DecisionRoll() % 100 < 10) {
            wrist_ready_ = now + 160;
            EquipmentHit(e, data_->wrist_proc);
        }
        if (critical && data_->shoe_proc != INVALID_SLOT && now >= shoe_ready_) {
            shoe_ready_ = now + 160;
            EquipmentHit(e, data_->shoe_proc);
        }
        if (!periodic && data_->belt_low != INVALID_SLOT && now >= belt_ready_ && DecisionRoll() % 100 < 20) {
            belt_ready_ = now + 480;
            SetAura(e, DecisionRoll() % 100 < 30 ? data_->belt_low : data_->belt_high, 1);
        }
    }

    // Distances in the encounter editor are measured along the same ray.
    // Select before rolling: a proc or a knockback on one hit must not change
    // the recipient set of an already released pulse.
    struct Recipients
    {
        std::array<Slot, MaxEncounterTargets> ids;
        int size = 0;
    };

    Slot CasterOrigin(const State &s, const Area &area) const
    {
        return area.field_condition == INVALID_SLOT || Stacks(s, area.field_condition) ? area.field : INVALID_SLOT;
    }

    Recipients InRange(const State &s, const Area &area, double placement, std::uint32_t allowed = ~0u) const
    {
        Recipients result;
        double center = area.center == AreaCenter::Caster ? 0. : s.target_distance;
        int radius = area.radius;
        if (const auto origin = CasterOrigin(s, area);
            area.center == AreaCenter::Caster && origin != INVALID_SLOT && Stacks(s, origin))
            center = timers_[origin].placed_at;
        if (area.center == AreaCenter::Ground) {
            if (placement >= 0) {
                center = placement;
            } else if (area.field != INVALID_SLOT) {
                const auto &field = timers_[area.field];
                center = field.placed_at;
                if (area.shrink_interval)
                    radius -= std::clamp((s.now - field.placed_frame) / area.shrink_interval - 1, 0, 4);
            } else if (pulse_origin_ >= 0) {
                center = pulse_origin_;
            }
        }
        const auto &tracks = data_->config.encounter.targets;
        const auto inReach = [&](double position) {
            const int reach = position < center && area.rear_radius >= 0 ? area.rear_radius : radius;
            return std::abs(position - center) <= reach + 1e-8;
        };
        // An implicit boss occupies slot zero too. Use the same origin, radius
        // and required stacks whether or not bystanders were configured.
        if (tracks.size() <= 1) {
            if ((allowed & 1u) && !area.exclude_primary && Present(s.now) && inReach(s.target_distance) &&
                (area.required == INVALID_SLOT || s.TargetStacks(area.required) >= area.layers)) {
                result.ids[result.size++] = active_;
            }
            return result;
        }
        std::array<double, MaxEncounterTargets> distances;
        for (Slot i = 0; i < tracks.size(); ++i) {
            if (!(allowed & (1u << i)) || s.now < tracks[i].enter || s.now >= tracks[i].leave) continue;
            const bool primary = i == active_;
            if (primary && area.exclude_primary) continue;
            const double position = primary ? s.target_distance : targets_[i].distance;
            if (!inReach(position)) continue;
            const double d = std::abs(position - center);
            if (!primary && area.bounce_exclusion != INVALID_SLOT && targets_[i].stacks[area.bounce_exclusion]) continue;
            if (area.required != INVALID_SLOT) {
                const auto &stacks = primary ? s.target_buff_stacks : targets_[i].stacks;
                if (stacks[area.required] < area.layers) continue;
            }
            const double priority = primary ? -1. : d;
            int pos = result.size;
            while (pos && distances[result.ids[pos - 1]] > priority) {
                result.ids[pos] = result.ids[pos - 1];
                --pos;
            }
            result.ids[pos] = i;
            distances[i] = priority;
            ++result.size;
        }
        result.size = std::min(result.size, area.limit);
        return result;
    }

    template <class E>
    void Strike(E &e, Slot effect, int rank = 1, std::optional<unsigned> dot_snapshot = {}, int multiplier = 1,
                int final_bonus = 0, double placement = -1.)
    {
        const auto &shape = data_->areas[effect];
        const bool expand = shape.double_limit_aura != INVALID_SLOT && Stacks(e.GetState(), shape.double_limit_aura);
        if (dot_snapshot || (shape.limit <= 1 && !expand)) {
            StrikeOne(e, effect, rank, dot_snapshot, multiplier, final_bonus);
            return;
        }
        auto area = shape;
        if (expand) area.limit *= 2;
        if (area.mark_on_cast) area.required = INVALID_SLOT;
        const auto victims = InRange(e.GetState(), area, placement, area.mark_on_cast ? channel_recipients_ : ~0u);
        const auto original = active_;
        bool primary_crit = false, primary_hit = false;
        for (int i = 0; i < victims.size; ++i) {
            const auto target = victims.ids[i];
            if (area.bounce_exclusion != INVALID_SLOT && i > 1)
                area.secondary_scale = area.secondary_scale * data_->areas[effect].secondary_scale / 1024;
            OnTarget(e, target, [&] {
                auto component = effect;
                const auto &s = e.GetState();
                for (const auto &variant : book().hits[effect].recipient_hits) {
                    if (variant.aura != INVALID_SLOT && Stacks(s, variant.aura) != variant.stacks) continue;
                    if (variant.beyond && s.target_distance <= variant.beyond) continue;
                    component = variant.effect;
                    break;
                }
                const bool landed = StrikeOne(e, component, rank, {}, multiplier, final_bonus, &area, target != original, victims.size);
                if (target == original && landed) {
                    primary_hit = true;
                    primary_crit = last_critical_;
                }
            });
        }
        if (area.bounce_exclusion != INVALID_SLOT && victims.size > 1) {
            area.secondary_scale = area.secondary_scale * data_->areas[effect].secondary_scale / 1024;
            StrikeOne(e, effect, rank, {}, multiplier, final_bonus, &area, true, victims.size);
        }
        last_critical_ = primary_crit;
        if (area.post_after_area && primary_hit) {
            Apply(e, effect, data_->post_damage[effect]);
            last_critical_ = primary_crit;
        }
    }


    template <class E>
    bool StrikeOne(E &e, Slot effect, int rank, std::optional<unsigned> dot_snapshot, int multiplier, int final_bonus,
                   const Area *area = nullptr, bool secondary = false, int recipients = 1)
    {
        if (!Present(e.GetState().now)) return false;
        const int reach = book().hits[effect].impact_range;
        if (!dot_snapshot && reach && e.GetState().target_distance > reach) return false;
        if (!data_->pre_damage[effect].empty()) Apply(e, effect, data_->pre_damage[effect]);
        const bool periodic = dot_snapshot.has_value();
        unsigned snapshot = periodic ? *dot_snapshot : Snapshot(e.GetState(), effect, rank);
        const auto &hit = book().hits[effect];
        // Consume at the actual direct strike, never during DOT snapshotting
        // or a panel lookup. Post-hit follow-ups may run on the same frame.
        const int single_crit = team_ && !periodic && !hit.ticks && hit.physical &&
            !hit.fixed_equipment_damage && !hit.expected_critical ? team_->TakeDirectCrit(e.GetState().now, effect) : 0;
        if (single_crit || final_bonus || (area && ((recipients > 1 && area->extra_damage) || secondary))) {
            auto stats = versions_[snapshot];
            stats.critical += single_crit;
            stats.final_damage += final_bonus;
            if (area) {
                stats.damage += std::min(3, recipients - 1) * area->extra_damage;
                if (secondary) {
                    stats.pve -= area->primary_pve;
                    if (area->secondary_channel >= 0) stats.channel_override = area->secondary_channel;
                    stats.final_damage = (stats.final_damage + 1024) * area->secondary_scale / 1024 - 1024;
                }
            }
            if (capture_) {
                // An extra version has no standalone local snapshot. Finish
                // this fight normally and opt this actor out of compilation.
                variable_rotation_ = true;
                versions_.push_back(stats);
                factors_.push_back(PrepareDamageFactors(data_->config, stats));
                snapshot = static_cast<unsigned>(versions_.size() - 1);
            } else {
                snapshot = Version(stats);
            }
        }
        const auto  roll   = rng_.Next();
        const auto  chance = factors_[snapshot].critical_chance;
        // Keep the RNG sequence aligned even on skills that fold the chance into damage.
        last_critical_     = !hit.expected_critical && static_cast<int>(roll % 10000) < chance;
        const auto [fixed, spread] = hit.rank_base_spread.empty() ? std::pair{hit.fixed, hit.spread} : hit.rank_base_spread.at(rank - 1);
        const auto base = fixed + (spread ? rng_.Next() % (spread + 1) : 0);
        const auto live    = periodic ? Snapshot(e.GetState(), effect, rank) : snapshot;
        e.Log().Record(e.GetState().now,
                       effect,
                       active_,
                       static_cast<std::uint16_t>(rank),
                       roll,
                       base,
                       0,
                       last_critical_ ? RollResult::DOUBLE : RollResult::HIT,
                       effect,
                       0,
                       static_cast<std::uint16_t>(multiplier),
                       snapshot,
                       live);
        if (data_->has_gear_or_raid_effects && hit.triggers_equipment) {
            TriggerEquipment(e, periodic, last_critical_, versions_[live].overcome);
        }
        if (area && area->post_after_area && !secondary) return true;
        const auto &after = secondary && !area->repeat_triggers ? data_->secondary[effect] : data_->post_damage[effect];
        if (!after.empty()) {
            const bool critical = last_critical_;
            Apply(e, effect, after);
            last_critical_ = critical;
        }
        return true;
    }

    template <class E>
    void StartCooldown(E &e, Slot slot, tick_t cd)
    {
        auto       &s = e.MutableState();
        const auto &a = *data_->actions[slot];
        if (cd && a.charges > 1) {
            if (a.stance_cooldown && s.skill_energy[slot] < a.charges) queued_charge_times_[slot].push_back(cd);
            if (a.shared_repayment || s.skill_energy[slot] == a.charges) {
                recharge_at_[slot] = (a.shared_repayment ? std::max(s.now, recharge_at_[slot]) : s.now) + cd;
                e.Timers().ArmAt(cooldown_[slot], recharge_at_[slot]);
            }
            --s.skill_energy[slot];
            e.Log().RecordSkillEnergy(s.now, slot, s.skill_energy[slot]);
            if (!s.skill_energy[slot]) {
                s.skill_ready_at[slot] = recharge_at_[slot];
                e.Log().RecordSkillCooldown(s.now, slot, recharge_at_[slot]);
            }
        } else if (cd) {
            s.skill_ready_at[slot] = s.now + cd;
            e.Log().RecordSkillCooldown(s.now, slot, s.now + cd);
            e.Timers().Arm(cooldown_[slot], cd);
        }
    }

    template <class E>
    void Recharge(E &e, Slot slot)
    {
        auto       &s = e.MutableState();
        const auto &a = *data_->actions[slot];
        if (a.charges > 1 && s.skill_energy[slot] < a.charges) {
            s.skill_energy[slot] = a.shared_repayment ? a.charges : s.skill_energy[slot] + 1;
            e.Log().RecordSkillEnergy(s.now, slot, s.skill_energy[slot]);
            s.skill_ready_at[slot] = s.now;
            e.Log().RecordSkillCooldown(s.now, slot, s.now);
            if (s.skill_energy[slot] < a.charges) {
                auto cd = data_->skills[slot].cooldown;
                if (a.stance_cooldown) {
                    cd = queued_charge_times_[slot].front();
                    queued_charge_times_[slot].erase(queued_charge_times_[slot].begin());
                } else if (a.hasted_cd) cd = Hasted(cd);
                recharge_at_[slot] = s.now + cd;
                e.Timers().ArmAt(cooldown_[slot], recharge_at_[slot]);
            }
        }
    }

    template <class E>
    void ShortenCooldown(E &e, Slot slot, tick_t refund)
    {
        auto &s = e.MutableState();
        const auto charges = data_->actions[slot]->charges;
        if (charges > 1) {
            if (s.skill_energy[slot] >= charges) return;
            // A refund advances the entire serial recharge queue, including the
            // following charge if the first one finishes during the refund.
            tick_t credit = refund;
            while (s.skill_energy[slot] < charges) {
                const auto left = std::max<tick_t>(0, recharge_at_[slot] - s.now);
                if (credit < left) {
                    recharge_at_[slot] -= credit;
                    if (!s.skill_energy[slot]) {
                        s.skill_ready_at[slot] = recharge_at_[slot];
                        e.Log().RecordSkillCooldown(s.now, slot, recharge_at_[slot]);
                    }
                    e.Timers().ArmAt(cooldown_[slot], recharge_at_[slot]);
                    break;
                }
                credit -= left;
                e.Timers().Cancel(cooldown_[slot]);
                Recharge(e, slot);
            }
            return;
        }
        const auto ready = std::max(s.now, s.skill_ready_at[slot] - refund);
        if (s.skill_ready_at[slot] > s.now) {
            s.skill_ready_at[slot] = ready;
            if (ready == s.now) {
                e.Timers().Cancel(cooldown_[slot]);
            } else {
                e.Timers().ArmAt(cooldown_[slot], ready);
            }
            e.Log().RecordSkillCooldown(s.now, slot, ready);
        }
    }

    template <class E>
    void ChangeResource(E &e, Slot slot, int delta, Slot action = INVALID_SLOT)
    {
        auto       &s     = e.MutableState();
        const auto &r     = data_->resources[slot];
        int        &value = ResourceAt(s, slot);
        const int capacity = r.high + (r.capacity_aura == INVALID_SLOT ? 0 : r.capacity_per_stack * Stacks(s, r.capacity_aura));
        const int next = std::clamp(value + delta, r.low, capacity);
        if (value == next) {
            return;
        }
        const int spent = value - next;
        value           = next;
        if (r.mana) {
            s.mana = static_cast<double>(next) / r.high;
        }
        e.Log().RecordResources(s.now, s.qidian, s.energy, s.rage, spent > 0 ? action : INVALID_SLOT);
        if (r.spent_hit != INVALID_SLOT && spent > 0) {
            for (int i = 0; i < spent / r.spent_per_point; ++i) {
                Strike(e, r.spent_hit);
            }
        }
        if (r.on_spend != INVALID_SLOT && spent >= r.spent_per_point &&
            std::ranges::find(data_->config.talents, r.spend_talent) != data_->config.talents.end())
        {
            ChangeResource(e, r.on_spend, spent / r.spent_per_point);
        }
    }

    template <class E>
    void SetAura(E &e, Slot slot, int change, tick_t duration_override = 0, int dot_bonus = 0)
    {
        auto       &s       = e.MutableState();
        const auto &a       = book().auras[slot];
        const auto &def     = book().buffs[slot];
        if (change > 0 && a.unique_target && targets_.size() > 1) {
            for (Slot other = 0; other < targets_.size(); ++other) {
                if (other == active_ || !targets_[other].stacks[slot]) continue;
                OnTarget(e, other, [&] { SetAura(e, slot, -Stacks(s, slot)); });
            }
        }
        auto       &timer   = timers_[slot];
        auto       &stacks  = (a.target ? s.target_buff_stacks : s.self_buff_stacks)[slot];
        auto       &expires = (a.target ? s.target_buff_expires_at : s.self_buff_expires_at)[slot];
        auto       &tick    = (a.target ? s.target_buff_tick_at : s.self_buff_tick_at)[slot];
        if (!stacks && change <= 0) {
            return;
        }
        const bool refresh = change > 0;
        stacks             = std::clamp(stacks + change, 0, data_->aura_stack_caps[slot]);
        if (!stacks) {
            expires = tick = timer.remaining = 0;
            timer.pending_pulses.clear();
            e.Timers().Cancel(timer.expiry);
            e.Timers().Cancel(timer.tick);
        } else if (refresh) {
            const auto origin = a.placement_source;
            timer.placed_at = origin != INVALID_SLOT && timers_[origin].placed_target != INVALID_SLOT
                                  ? timers_[origin].placed_at : s.target_distance;
            timer.placed_frame = s.now;
            timer.placed_target = active_;
            timer.interval_remainder = 0;
            const int interval = PulseInterval(s, slot);
            tick_t    duration = duration_override ? duration_override : def.duration;
            if (data_->dot_effects[slot] != INVALID_SLOT) {
                timer.snapshot = Snapshot(s, data_->dot_effects[slot], 1, dot_bonus);
                timer.remaining =
                    a.max_remaining_ticks ? std::min(a.max_remaining_ticks, timer.remaining + data_->dot_ticks[slot])
                                          : data_->dot_ticks[slot];
                if (!timer.remaining) {
                    throw std::logic_error("periodic effect has no ticks");
                }
                duration = interval * timer.remaining;
            }
            if (interval > 0) {
                if (!a.keep_next_tick || tick <= s.now) {
                    tick = s.now + (a.first_tick ? a.first_tick : interval);
                }
                if (data_->dot_effects[slot] != INVALID_SLOT) {
                    duration = tick - s.now + (timer.remaining - 1) * interval;
                }
                if (a.scheduled_pulses) {
                    // Refresh retains outstanding frames; only additional ticks use the new application interval.
                    auto &pending = timer.pending_pulses;
                    if (pending.size() > static_cast<std::size_t>(a.scheduled_pulses)) pending.resize(a.scheduled_pulses);
                    while (pending.size() < static_cast<std::size_t>(a.scheduled_pulses))
                        pending.push_back((pending.empty() ? s.now : pending.back()) + interval);
                    tick = pending.front();
                    duration = pending.back() - s.now;
                }
                e.Timers().ArmAt(timer.tick, tick);
            }
            expires = duration ? s.now + duration : 0;
            if (duration) {
                e.Timers().ArmAt(timer.expiry, expires);
            } else {
                e.Timers().Cancel(timer.expiry);
            }
        }
        e.Log().RecordBuff(s.now, a.target, slot, expires, tick, stacks);
        if (refresh && a.scheduled_pulses) Apply(e, INVALID_SLOT, data_->pulses[slot]);
    }

    template <class E>
    void RecordDistinct(E &e, const Step &step, int id)
    {
        const auto &s = e.GetState();
        if (distinct_until_.at(id) > s.now) {
            for (unsigned i = 0; i < distinct_until_.size(); ++i) {
                if (step.clear_repeated & (1u << i)) {
                    distinct_until_[i] = 0;
                }
            }
        } else {
            distinct_until_[id] = step.duration ? s.now + step.duration : std::numeric_limits<tick_t>::max();
            if (std::ranges::count_if(distinct_until_, [&](tick_t at) { return at > s.now; }) == step.maximum)
            {
                distinct_until_.fill(0);
                SetAura(e, step.slot, 1);
            }
        }
    }

    template <class E>
    struct SchoolFrame final : EffectContext
    {
        Rules &rules;
        E &engine;
        SchoolFrame(Rules &r, E &e, Slot action) : EffectContext(e.GetState(), action == INVALID_SLOT ? nullptr : r.data_->actions[action]), rules(r), engine(e) {}
        int Stacks(Slot slot) const override { return rules.Stacks(state, slot); }
        int Resource(Slot slot) const override { return ResourceAt(engine.MutableState(), slot); }
        void ChangeResource(Slot slot, int delta) override { rules.ChangeResource(engine, slot, delta); }
        void SetAura(Slot slot, int delta, tick_t duration, int dot_bonus) override
        {
            rules.SetAura(engine, slot, delta, duration, dot_bonus);
        }
        void Hit(Slot slot, int rank) override { rules.Strike(engine, slot, rank); }
        void HitWithBonus(Slot slot, int rank, int bonus) override
        {
            rules.Strike(engine, slot, rank, {}, 1, bonus);
        }
        bool TryStartGcd(Slot group, tick_t frames) override
        {
            if (state.gcd_ready_at[group] > state.now) return false;
            const auto ready = state.now + rules.Hasted(frames);
            SetGcd(engine.MutableState(), engine.Log(), group, ready);
            engine.Timers().ArmAt(rules.gcd_[group], ready);
            return true;
        }
        void StartCooldown(Slot slot) override { rules.StartCooldown(engine, slot, rules.data_->skills[slot].cooldown); }
        void ShortenCooldown(Slot slot, tick_t frames) override { rules.ShortenCooldown(engine, slot, frames); }
        uint64_t Roll() override { return rules.DecisionRoll(); }
        int PanelCritBasisPoints() const override
        {
            // 断潮 checks the current physical panel, before skill-specific modifiers.
            Stats bonus{};
            if (rules.team_) rules.team_->Apply(state.now, true, bonus);
            return rules.data_->crit_basis_points + rules.EquipmentCritBonus(rules.EquipmentCritRating(state)) + bonus.critical;
        }
        void RecordDistinct(const Step &step, int id) override { rules.RecordDistinct(engine, step, id); }
    };

    template <class E>
    void Apply(E &e, Slot action, const std::vector<Step> &steps)
    {
        auto &s = e.MutableState();
        for (const auto &step : steps) {
            // An area pulse can still hit bystanders after its anchor moves.
            const bool areaPulse = step.op == Op::Hit && data_->areas[step.slot].limit > 1;
            if (step.range && !areaPulse) {
                const double distance = TargetDistance(s, step.range_origin);
                if ((step.range > 0 && distance > step.range) || (step.range < 0 && distance <= -step.range)) continue;
            }
            if ((step.captured && !captured_) || (step.empowered_channel && !empowered_channel_)) {
                continue;
            }
            if (step.blocked_by != INVALID_SLOT && Stacks(s, step.blocked_by)) continue;
            if (step.condition != INVALID_SLOT && ((Stacks(s, step.condition) > 0) == step.absent)) {
                continue;
            }
            if ((step.exact_stacks && Stacks(s, step.condition) != step.exact_stacks) ||
                (step.min_stacks && Stacks(s, step.condition) < step.min_stacks))
            {
                continue;
            }
            if (step.same_target && timers_[step.condition].placed_target != active_) continue;
            if (step.minimum_aura_time && s.self_buff_expires_at[step.condition] - s.now < step.minimum_aura_time) continue;
            if (step.resource != INVALID_SLOT &&
                (ResourceAt(s, step.resource) < step.minimum || ResourceAt(s, step.resource) > step.maximum))
            {
                continue;
            }
            const int life = static_cast<int>(std::lround(s.target_life * 10000));
            if (life <= step.life_low || life > step.life_high) {
                continue;
            }
            const Slot slot = step.slot;
            const int  n    = step.amount;
            switch (step.op) {
                case Op::RecordDistinct: RecordDistinct(e, step, n); break;
                case Op::AutoAttack:
                    if (manual_attack_) break;
                    [[fallthrough]];
                case Op::School: {
                    SchoolFrame<E> frame(*this, e, action);
                    step.effect(frame, step);
                    break;
                }
                case Op::SpendStackGroups:
                {
                    const int count = Stacks(s, slot) / n;
                    if (count) {
                        SetAura(e, slot, -n * count);
                        for (int i = 0; i < count; ++i) {
                            Strike(e, step.extra);
                        }
                    }
                    break;
                }
                case Op::StackStageHit:
                {
                    const int stage = Stacks(s, step.extra);
                    if (stage > 0) {
                        const auto effect = static_cast<Slot>(slot + stage - 1);
                        Strike(e, effect);
                    }
                    break;
                }
                case Op::StackRankHit:
                {
                    const int rank = Stacks(s, static_cast<Slot>(n)) + step.rank_offset;
                    if (rank) {
                        Strike(e, slot, rank);
                    }
                    break;
                }
                case Op::LinkedHit:
                {
                    const auto linked = timers_[step.condition].placed_target;
                    if (linked != INVALID_SLOT) OnTarget(e, linked, [&] { Strike(e, slot); });
                    break;
                }
                case Op::HitRecipient:
                    StrikeOne(e, slot, 1, {}, 1, 0);
                    break;
                case Op::ApplyInArea:
                {
                    const auto victims = InRange(s, data_->areas[action], -1.);
                    for (int i = 0; i < victims.size; ++i)
                        OnTarget(e, victims.ids[i], [&] { SetAura(e, slot, n, step.duration); });
                    break;
                }
                case Op::Aim:
                    timers_[slot].placed_target = active_;
                    timers_[slot].placed_at = s.target_distance;
                    break;
                case Op::HitsPerPoint:
                case Op::HitsPerStack:
                case Op::Hit:
                {
                    const int count = step.op == Op::Hit            ? n
                                      : step.op == Op::HitsPerStack ? Stacks(s, static_cast<Slot>(n))
                                                                    : ResourceAt(s, static_cast<Slot>(n));
                    for (int i = 0; i < count; ++i) {
                        Strike(e, slot);
                    }
                    break;
                }
                case Op::DelayedHit:
                {
                    if (step.extra != INVALID_SLOT && data_->areas[slot].limit > 1) {
                        // A stack-based volley snapshots the rank on each target at release.
                        const auto victims = InRange(s, data_->areas[slot], -1.);
                        for (int i = 0; i < victims.size; ++i) {
                            OnTarget(e, victims.ids[i], [&] {
                                const int stacks = Stacks(s, step.extra);
                                const int rank = stacks + step.rank_offset;
                                if (rank) delayed_.push({s.now+n, delay_sequence_++, slot, rank, active_, s.target_distance, true});
                                if (step.consume_rank && stacks) SetAura(e, step.extra, -stacks);
                            });
                        }
                        if (!delayed_.empty()) e.Timers().ArmAt(delayed_timer_, delayed_.top().frame);
                        break;
                    }
                    const int rank = step.extra == INVALID_SLOT ? 1 : Stacks(s, step.extra) + step.rank_offset;
                    if (!rank) break;
                    delayed_.push({ s.now + n, delay_sequence_++, slot, rank, active_, s.target_distance });
                    e.Timers().ArmAt(delayed_timer_, delayed_.top().frame);
                    break;
                }
                case Op::PulseHit:
                {
                    const int rank = completed_pulses_ + 1;
                    Strike(e, slot, rank);
                    break;
                }
                case Op::ProcHit:
                    if (static_cast<int>(DecisionRoll() & 1023) < n) {
                        Strike(e, slot);
                    }
                    break;
                case Op::Add:
                    SetAura(e, slot, n, step.duration);
                    if (step.place_at_caster) timers_[slot].placed_at = 0.;
                    break;
                case Op::RefreshExisting:
                    if (Stacks(s, slot)) SetAura(e, slot, 1);
                    break;
                case Op::AddOnCrit:
                    variable_rotation_ = true;
                    if (last_critical_) {
                        SetAura(e, slot, n);
                    }
                    break;
                case Op::ResourceAura:
                {
                    const auto r = static_cast<Slot>(n);
                    SetAura(e, slot, 1, book().buffs[slot].duration * ResourceAt(s, r) / data_->resources[r].high);
                    break;
                }
                case Op::ResourceStacks:
                {
                    const int delta = ResourceAt(s, static_cast<Slot>(n)) - Stacks(s, slot);
                    if (delta) {
                        SetAura(e, slot, delta);
                    }
                    break;
                }
                case Op::Remove: SetAura(e, slot, -n); break;
                case Op::Resource: ChangeResource(e, slot, n, action); break;
                case Op::Burst:
                {
                    auto     &t      = timers_[slot];
                    const int stacks = Stacks(s, slot);
                    if (stacks && t.remaining) {
                        Strike(e, data_->dot_effects[slot], 1, t.snapshot, t.remaining * stacks);
                        SetAura(e, slot, -stacks);
                    }
                    break;
                }
                case Op::ManaQuarters:
                {
                    const int value = std::clamp(static_cast<int>(std::lround(s.mana * 400)) + n, 0, 400);
                    ChangeResource(e, slot, value / 4 - ResourceAt(s, slot));
                    s.mana = value / 400.;
                    break;
                }
                // Convert an active periodic effect to its faster tick period, preserving its expiry frame.
                case Op::CompressPeriodic:
                {
                    const auto end = s.target_buff_expires_at[slot];
                    if (!Stacks(s, slot) || end <= s.now) break;
                    SetAura(e, slot, -Stacks(s, slot));
                    const Slot next = step.extra;
                    SetAura(e, next, 1);
                    const int interval = PulseInterval(s, next);
                    timers_[next].remaining = (end - s.now + interval - 1) / interval;
                    // The last tick lands on the original expiry, including a partial first interval.
                    const auto first = end - (timers_[next].remaining - 1) * interval;
                    s.target_buff_expires_at[next] = end;
                    s.target_buff_tick_at[next] = first;
                    e.Timers().ArmAt(timers_[next].expiry, end);
                    e.Timers().ArmAt(timers_[next].tick, first);
                    e.Log().RecordBuff(s.now, true, next, end, first, 1);
                    break;
                }
                case Op::AdvanceAndRestartTicks:
                case Op::AdvanceTicks:
                {
                    auto       &t     = timers_[slot];
                    const auto &a     = book().auras[slot];
                    const int   count = std::min(t.remaining, n), stacks = Stacks(s, slot);
                    if (!stacks || !count) {
                        break;
                    }
                    for (int i = 0; i < count; ++i) {
                        Strike(e, data_->dot_effects[slot], 1, t.snapshot, stacks);
                    }
                    t.remaining -= count;
                    if (!t.remaining) {
                        SetAura(e, slot, -stacks);
                    } else {
                        auto      &next     = (a.target ? s.target_buff_tick_at : s.self_buff_tick_at)[slot];
                        const auto interval = PulseInterval(s, slot);
                        if (step.op == Op::AdvanceAndRestartTicks) {
                            next = s.now + interval;
                            e.Timers().ArmAt(t.tick, next);
                        }
                        auto &expiry = (a.target ? s.target_buff_expires_at : s.self_buff_expires_at)[slot];
                        expiry       = next + (t.remaining - 1) * interval;
                        e.Timers().ArmAt(t.expiry, expiry);
                        e.Log().RecordBuff(s.now, a.target, slot, expiry, next, stacks);
                    }
                    break;
                }
                case Op::ExtraTick:
                {
                    const auto stacks = Stacks(s, slot);
                    if (stacks && timers_[slot].remaining > 0) {
                        Strike(e, data_->dot_effects[slot], 1, timers_[slot].snapshot, stacks);
                    }
                    break;
                }
                case Op::ResourceHit:
                {
                    const auto level = ResourceAt(s, static_cast<Slot>(n));
                    if (level > 0) {
                        const Slot effect = static_cast<Slot>(slot + level - 1);
                        Strike(e, effect);
                    }
                    break;
                }
                case Op::CycleHit:
                {
                    if (s.now >= combo_until_[action]) {
                        combo_[action] = 0;
                    }
                    const Slot effect = static_cast<Slot>(slot + combo_[action]);
                    Strike(e, effect);
                    combo_[action]       = (combo_[action] + 1) % n;
                    combo_until_[action] = s.now + data_->actions[action]->chain_window;
                    break;
                }
                case Op::ProlongOnCrit:
                    variable_rotation_ = true;
                    if (!last_critical_) break;
                    [[fallthrough]];
                case Op::ProlongAura:
                {
                    if (!Stacks(s, slot)) {
                        break;
                    }
                    auto &expires = (book().auras[slot].target ? s.target_buff_expires_at : s.self_buff_expires_at)[slot];
                    auto &pending = timers_[slot].pending_pulses;
                    if (!pending.empty()) {
                        const int interval = PulseInterval(s, slot);
                        const int count = std::max(1, (n + interval / 2) / interval);
                        for (int i = 0; i < count; ++i) pending.push_back(pending.back() + interval);
                        expires = pending.back();
                    } else expires = step.duration ? std::min(expires + n, s.now + step.duration) : expires + n;
                    e.Timers().ArmAt(timers_[slot].expiry, expires);
                    const auto next = (book().auras[slot].target ? s.target_buff_tick_at : s.self_buff_tick_at)[slot];
                    e.Log().RecordBuff(s.now, book().auras[slot].target, slot, expires, next, Stacks(s, slot));
                    break;
                }
                case Op::SpawnField:
                case Op::ExtendLatestField:
                {
                    // Each field owns its existing tick clock. Only the newest one may be extended.
                    auto &index = timers_[slot].newest;
                    if (step.op == Op::SpawnField) {
                        index = (index + 1) % n;
                    }
                    if (index < 0) {
                        break;
                    }
                    const Slot field    = static_cast<Slot>(slot + index);
                    const int  interval = book().buffs[field].interval;
                    const bool targeted = book().auras[field].target;
                    auto &field_end = (targeted ? s.target_buff_expires_at : s.self_buff_expires_at)[field];
                    if (step.op == Op::SpawnField) {
                        SetAura(e, field, 1, step.duration);
                    } else {
                        const auto next = (targeted ? s.target_buff_tick_at : s.self_buff_tick_at)[field];
                        if (!Stacks(s, field) || next <= s.now) {
                            break;
                        }
                        field_end = std::min(field_end + step.duration, next + (step.maximum - 1) * interval);
                        e.Timers().ArmAt(timers_[field].expiry, field_end);
                        e.Log().RecordBuff(s.now, targeted, field, field_end, next, 1);
                    }
                    const auto &ends = book().auras[step.extra].target ? s.target_buff_expires_at : s.self_buff_expires_at;
                    const auto end = std::max(ends[step.extra], field_end);
                    SetAura(e, step.extra, 1, end - s.now);
                    break;
                }
                case Op::AccelerateFields:
                {
                    // A push affects every active instance, without overwriting an earlier pending hit.
                    tick_t latest = s.now;
                    for (int i = 0; i < n; ++i) {
                        const auto field = static_cast<Slot>(slot + i);
                        auto &rate = s.target_buff_stacks[field];
                        if (!rate) continue;
                        auto &timer = timers_[field];
                        rate = std::min(rate + 1, data_->aura_stack_caps[field]);
                        auto &end = s.target_buff_expires_at[field];
                        auto &tick = s.target_buff_tick_at[field];
                        end += step.duration;
                        latest = std::max(latest, end);
                        const int interval = data_->base_intervals[field];
                        const auto next = s.now + std::max(1, interval / rate);
                        timer.interval_remainder = 0;
                        if (!tick || next <= tick) {
                            tick = next;
                            timer.interval_remainder = interval % rate;
                            e.Timers().ArmAt(timer.tick, tick);
                        }
                        e.Timers().ArmAt(timer.expiry, end);
                        e.Log().RecordBuff(s.now, true, field, end, tick, rate);
                    }
                    if (latest > s.now) SetAura(e, step.extra, 1, latest - s.now);
                    break;
                }
                case Op::RetimePulse:
                {
                    if (!Stacks(s, slot)) {
                        break;
                    }
                    const auto next           = std::max(s.now, timers_[slot].last_pulse + PulseInterval(s, slot));
                    s.self_buff_tick_at[slot] = next;
                    e.Timers().ArmAt(timers_[slot].tick, next);
                    e.Log().RecordBuff(s.now, false, slot, s.self_buff_expires_at[slot], next, Stacks(s, slot));
                    break;
                }
                case Op::ConvertStacks:
                {
                    const int count = Stacks(s, slot);
                    if (count) {
                        SetAura(e, slot, -count);
                        SetAura(e, step.extra, count);
                    }
                    break;
                }
                case Op::ToggleAura: SetAura(e, slot, Stacks(s, slot) ? -1 : 1, step.duration); break;
                case Op::BuildCharge:
                {
                    if (Stacks(s, step.extra) < book().buffs[step.extra].max_stacks) {
                        if (Stacks(s, slot) + 1 >= n) {
                            SetAura(e, slot, -n);
                            SetAura(e, step.extra, 1);
                        } else {
                            SetAura(e, slot, 1);
                        }
                    }
                    break;
                }
                case Op::ChanceAura:
                    if (static_cast<int>(DecisionRoll() % 10000) < n) {
                        SetAura(e, slot, 1);
                    }
                    break;
                case Op::SpendCharge:
                    StartCooldown(e, slot, data_->skills[slot].cooldown);
                    break;
                case Op::RemainingTimeHit:
                {
                    const auto left = std::max(0, s.self_buff_expires_at[step.extra] - s.now);
                    const int rank = std::clamp((left + 15) / 16, 1, static_cast<int>(book().hits[slot].rank_channels.size()));
                    Strike(e, slot, rank);
                    break;
                }
                case Op::ExtendAura:
                {
                    const auto end = (book().auras[slot].target ? s.target_buff_expires_at : s.self_buff_expires_at)[slot];
                    const auto remaining = std::max<tick_t>(0, end - s.now);
                    const auto duration = remaining + step.duration;
                    if (duration <= 0) SetAura(e, slot, -Stacks(s, slot));
                    else SetAura(e, slot, 1, n > 1 ? std::min(duration, n) : duration);
                    break;
                }
                case Op::ResetGcd:
                case Op::ShortenGcd:
                    if (s.gcd_ready_at[slot] > s.now) {
                        const auto ready = step.op == Op::ResetGcd ? s.now : std::max(s.now, s.gcd_ready_at[slot] - n);
                        SetGcd(s, e.Log(), slot, ready);
                        e.Timers().ArmAt(gcd_[slot], ready);
                    }
                    break;
                case Op::ApproachTarget:
                    if (s.target_distance > n) {
                        s.target_distance = 4.;
                        e.Log().RecordTarget(s.now, MutationKind::TARGET_DISTANCE, 400);
                    }
                    break;
                case Op::ShortenRemainingCd:
                case Op::SuppressCooldown:
                case Op::ShortenCd:
                {
                    int refund = step.op == Op::ShortenRemainingCd ? std::max(0, s.skill_ready_at[slot] - s.now) * n / 100 : n;
                    if (step.op == Op::SuppressCooldown) {
                        const auto end = data_->actions[slot]->charges > 1 ? recharge_at_[slot] : s.skill_ready_at[slot];
                        const auto remaining = std::max<tick_t>(0, end - s.now);
                        const auto window    = std::max<tick_t>(0, s.self_buff_expires_at[step.extra] - s.now);
                        refund               = std::min(window, remaining) * n / 1024;
                        if (!refund) {
                            break;
                        }
                    }
                    ShortenCooldown(e, slot, refund);
                    break;
                }
                case Op::RollResetCd:
                    if (s.skill_ready_at[slot] <= s.now || static_cast<int>(DecisionRoll() % 10000) >= n) {
                        break;
                    }
                    [[fallthrough]];
                case Op::ResetCd:
                {
                    s.skill_ready_at[slot] = s.now;
                    e.Timers().Cancel(cooldown_[slot]);
                    recharge_at_[slot] = 0;
                    if (data_->actions[slot]->stance_cooldown) queued_charge_times_[slot].clear();
                    if (data_->actions[slot]->charges > 1) {
                        s.skill_energy[slot] = data_->actions[slot]->charges;
                        e.Log().RecordSkillEnergy(s.now, slot, s.skill_energy[slot]);
                    }
                    e.Log().RecordSkillCooldown(s.now, slot, s.now);
                    break;
                }
            }
        }
    }

    template <class E>
    void CastState(E &e, Slot slot, tick_t frame, bool channel)
    {
        auto &s                                                   = e.MutableState();
        (channel ? s.skill_casting_at : s.skill_prepare_at)[slot] = frame;
        (channel ? s.casting_skill : s.preparing_skill)           = frame ? slot : INVALID_SLOT;
        if (channel) {
            const auto marker=data_->actions[slot]->clear_on_channel_end;
            if (!frame && marker!=INVALID_SLOT) SetAura(e,marker,-Stacks(s,marker));
            e.Log().RecordCasting(s.now, slot, frame, frame != 0);
        } else {
            e.Log().RecordPrepare(s.now, slot, frame, frame != 0);
        }
    }

public:
    tick_t MistReady() const { return mist_ready_; }

    explicit Rules(Preparation p, const LiveTeam *team = nullptr) : team_(team), data_(std::move(p)) { }

    bool FixedRotation() const { return !variable_rotation_; }

    void CaptureLocalSnapshots(std::vector<LocalSnapshot> &out)
    {
        if (!team_ || !data_->has_gear_or_raid_effects || data_->config.encounter.targets.size() > 1)
            throw std::logic_error("local snapshots require a live single-target raid");
        next_capture_ = &out;
    }

    const auto &Factors() const { return factors_; }

    const Prepared &Data() const { return *data_; }

    const auto &Versions() const { return versions_; }

    value_t Reduce(const DamageIntent &h) const
    {
        return Damage(data_->config, DamageGrouping::MakeKey(h), factors_[h.snapshot_version], factors_[h.live_version]);
    }

    template <class E>
    void Setup(E &e)
    {
        const auto &b = book();
        manual_attack_ = b.manual_attack != INVALID_SLOT && e.HasAction(b.manual_attack);
        if (e.GetState().skill_ready_at.size() != b.skills.size() || e.GetState().self_buff_stacks.size() != b.buffs.size())
        {
            throw std::invalid_argument("macro does not match the specialization");
        }
        for (Slot i = 0; i < b.skills.size(); ++i) {
            cooldown_.push_back(e.Timers().Create({ TimerKind::SKILL_COOLDOWN, i }, 2));
        }
        for (Slot i = 0; i < b.buffs.size(); ++i) {
            timers_.push_back({ e.Timers().Create({ TimerKind::BUFF_DURATION, i }, 20),
                                e.Timers().Create({ TimerKind::BUFF_INTERVAL, i }, 10) });
        }
        for (Slot i = 0; i < b.resources.size(); ++i) {
            regeneration_.push_back(e.Timers().Create({ TimerKind::RESOURCE_REGEN, i }, 5));
        }
        for (auto &timer : gcd_) {
            timer = e.Timers().Create({ TimerKind::MACRO_WAKE }, 2);
        }
        cast_          = e.Timers().Create({ TimerKind::SKILL_CASTING }, 15);
        delayed_timer_ = e.Timers().Create({ TimerKind::FIELD }, 12);
        version_slots_.resize(data_->config.raid_full ? 512 : 128);
        versions_.reserve(version_slots_.size() / 2);
        factors_.reserve(version_slots_.size() / 2);
        last_snapshot_.resize(b.skills.size());
        combo_.resize(b.skills.size());
        combo_until_.resize(b.skills.size());
        recharge_at_.resize(b.skills.size());
        queued_charge_times_.resize(b.skills.size());
        timeline_.Setup(e, data_->config.target_events);
        SetupTargets(e);
    }

    template <class E>
    void Reset(E &e, std::uint64_t seed)
    {
        auto &s  = e.MutableState();
        s.life   = data_->config.player_life;
        s.qidian = s.energy = s.rage = 0;
        s.target_life                = data_->config.target.life;
        s.target_distance            = data_->config.target.distance;
        if (!targets_.empty()) ResetTargets(e);
        for (Slot i : book().castable) {
            s.skill_gcd_group[i] = data_->skills[i].gcd ? data_->actions[i]->gcd_group : INVALID_SLOT;
            s.skill_energy[i]    = data_->actions[i]->charges;
        }
        for (Slot i = 0; i < data_->resources.size(); ++i) {
            const auto &r    = data_->resources[i];
            ResourceAt(s, i) = i == 0 ? data_->config.initial_qidian.value_or(r.initial) : r.initial;
            if (r.mana) {
                s.mana = static_cast<double>(ResourceAt(s, i)) / r.high;
            }
            if (r.regen_interval) {
                e.Timers().Arm(regeneration_[i], r.first_regen ? r.first_regen : r.regen_interval);
            }
        }
        for (auto &t : timers_) {
            t.remaining  = 0;
            t.placed_target = INVALID_SLOT;
            t.placed_at = 0.;
            t.pending_pulses.clear();
            t.newest     = -1;
            t.last_pulse = 0;
            t.snapshot   = 0;
        }
        pending_       = INVALID_SLOT;
        channel_recipients_ = 0;
        pulses_left_   = 0;
        last_critical_ = false;
        versions_.clear();
        factors_.clear();
        std::ranges::fill(version_slots_, 0u);
        std::ranges::fill(last_snapshot_, std::numeric_limits<unsigned>::max());
        wrist_ready_ = shoe_ready_ = belt_ready_ = 0;
        bracer_ready_ = adaptive_ready_ = trinket_ready_ = 0;
        speed_dot_ready_ = trial_shoe_ready_ = 0;
        pollen_window_ = -1;
        pollen_ready_ = pollen_hits_ = mist_ready_ = 0;
        captured_                                = false;
        finish_cd_                               = 0;
        deferred_swing_due_ = -1;
        while (!delayed_.empty()) {
            delayed_.pop();
        }
        delay_sequence_ = 0;
        if (book().pursuit_hit != INVALID_SLOT) cancelled_before_.fill(0);
        distinct_until_.fill(0);
        std::ranges::fill(combo_, 0);
        std::ranges::fill(combo_until_, 0);
        std::ranges::fill(recharge_at_, 0);
        for (auto &queue : queued_charge_times_) queue.clear();
        for (const auto aura : book().initial_auras) {
            SetAura(e, aura, 1);
        }
        variable_rotation_ = data_->wrist_proc != INVALID_SLOT || data_->shoe_proc != INVALID_SLOT ||
                             data_->belt_low != INVALID_SLOT;
        capture_ = std::exchange(next_capture_, nullptr);
        if (capture_) capture_->clear();
        rng_.Reset(seed);
        Apply(e, INVALID_SLOT, data_->opening);
        for (auto [slot, elapsed] : data_->opening_auras_elapsed) {
            SetAura(e, slot, 1);
            const auto &a = book().auras[slot];
            auto &expires = (a.target ? s.target_buff_expires_at : s.self_buff_expires_at)[slot];
            auto &tick = (a.target ? s.target_buff_tick_at : s.self_buff_tick_at)[slot];
            if (elapsed >= tick) throw std::logic_error("pre-pull aura must precede its first tick");
            e.Timers().ArmAt(timers_[slot].expiry, expires -= elapsed);
            e.Timers().ArmAt(timers_[slot].tick, tick -= elapsed);
            e.Log().RecordBuff(s.now, a.target, slot, expires, tick, 1);
        }
        for (auto [skill, remaining] : data_->opening_cooldowns) StartCooldown(e, skill, remaining);
        if (data_->opening_gcd > 0) {
            s.gcd_ready_at[0] = data_->opening_gcd;
            e.Timers().ArmAt(gcd_[0], data_->opening_gcd);
            e.Log().RecordGcd(s.now, 0, data_->opening_gcd);
        }
        timeline_.Reset(e, data_->config.target_events);
        if (data_->distant_target_aura != INVALID_SLOT && s.target_distance > data_->distant_threshold) SetAura(e, data_->distant_target_aura, 1);
    }

    bool CanAttempt(const State &s, const MacroLine &line) const
    {
        const auto slot = line.action_slot;
        const auto &a = *data_->actions[slot];
        if (pending_ != INVALID_SLOT && !a.allows_during(pending_) && !IsForceCast(line.command)) {
            return false;
        }
        if (s.skill_ready_at[slot] > s.now && a.bypass_cooldown_aura == INVALID_SLOT) {
            return false;
        }
        return !data_->skills[slot].gcd || a.alternate_gcd_aura != INVALID_SLOT || s.gcd_ready_at[a.gcd_group] <= s.now;
    }

    template <class E>
    bool Cast(E &e, const MacroLine &line, int pulse_limit = 0)
    {
        auto       &s    = e.MutableState();
        const auto  slot = line.action_slot;
        const auto &a    = *data_->actions[slot];
        const auto &d    = data_->skills[slot];
        const auto reject = [&](ActionBlockReason reason, double actual = 0, double required = 0, Slot subject = INVALID_SLOT) {
            if constexpr (E::debug_enabled) {
                e.RejectAction(reason, actual, required, subject);
            }
            return false;
        };
        const auto &cast_area = data_->areas[slot];
        if (!a.self_cast && !cast_area.mark_on_cast && !Present(s.now)) return reject(ActionBlockReason::DISTANCE);
        if (!data_->enabled_actions[slot]) {
            return reject(ActionBlockReason::MISSING_TALENT);
        }
        const int range = a.range_aura != INVALID_SLOT && Stacks(s, a.range_aura) ? a.aura_range : data_->ranges[slot];
        if (range) {
            const auto origin = cast_area.field_condition != INVALID_SLOT ? CasterOrigin(s, cast_area) : a.range_origin;
            const double distance = TargetDistance(s, origin);
            if (distance > data_->cast_reach.apply(range)) {
                // Caster-centered attacks need a recipient in reach, not necessarily
                // the currently selected enemy. Targeted casts keep the normal gate.
                const auto reachable = [&](const Step &step) {
                    if (step.op != Op::Hit && step.op != Op::CycleHit && step.op != Op::DelayedHit) return false;
                    const auto &area = data_->areas[step.slot];
                    if (area.limit <= 1 || area.center != AreaCenter::Caster) return false;
                    const auto targets = InRange(s, area, -1.);
                    return targets.size > 1 || (targets.size == 1 && targets.ids[0] != active_);
                };
                if (targets_.size() < 2 || !std::ranges::any_of(data_->impacts[slot], reachable))
                    return reject(ActionBlockReason::DISTANCE, distance, range);
            }
        }
        const bool bypass_cooldown_aura = a.bypass_cooldown_aura != INVALID_SLOT && Stacks(s, a.bypass_cooldown_aura);
        const bool weapon_free_cost = a.weapon_free_cost != INVALID_SLOT && Stacks(s, a.weapon_free_cost);
        if (s.skill_ready_at[slot] > s.now && !bypass_cooldown_aura) {
            return reject(ActionBlockReason::SKILL_COOLDOWN, s.skill_ready_at[slot] - s.now);
        }
        const int mana_cost = data_->mana_cost_quarters[slot];
        if (mana_cost && !weapon_free_cost && std::lround(s.mana * 400) < mana_cost) {
            return reject(ActionBlockReason::QIDIAN, s.mana * 100, mana_cost / 4.);
        }
        if (a.check_gcd_group != INVALID_SLOT && s.gcd_ready_at[a.check_gcd_group] > s.now) {
            return reject(ActionBlockReason::GLOBAL_COOLDOWN, s.gcd_ready_at[a.check_gcd_group] - s.now);
        }
        const bool alternate_group = a.alternate_gcd_aura != INVALID_SLOT && Stacks(s, a.alternate_gcd_aura);
        const auto group = alternate_group ? a.alternate_gcd_group : a.gcd_group;
        if (d.gcd && s.gcd_ready_at[group] > s.now) {
            return reject(ActionBlockReason::GLOBAL_COOLDOWN, s.gcd_ready_at[group] - s.now);
        }
        if (cast_area.mark_on_cast && !InRange(s, cast_area, -1.).size)
            return reject(ActionBlockReason::MISSING_BUFF, 0, cast_area.layers, cast_area.required);
        if ((a.required != INVALID_SLOT && Stacks(s, a.required) < a.required_layers && (a.execute_below < 0 || s.target_life * 10000 >= a.execute_below)) ||
            (a.required_any.front() != INVALID_SLOT && std::ranges::none_of(a.required_any, [&](Slot aura) {
                return aura != INVALID_SLOT && Stacks(s, aura);
            })) ||
            (a.forbidden != INVALID_SLOT && Stacks(s, a.forbidden)) ||
            (a.also_forbidden != INVALID_SLOT && Stacks(s, a.also_forbidden)))
        {
            return reject(ActionBlockReason::MISSING_BUFF);
        }
        if (a.required_link != INVALID_SLOT && Stacks(s, a.required_link) &&
            timers_[a.required_link].placed_target != active_) return reject(ActionBlockReason::MISSING_BUFF);
        if (a.nearby_placement != INVALID_SLOT && timers_[a.nearby_placement].placed_at > a.placement_reach)
            return reject(ActionBlockReason::DISTANCE, timers_[a.nearby_placement].placed_at, a.placement_reach);
        if (a.minimum_aura_time && s.self_buff_expires_at[a.required] - s.now < a.minimum_aura_time) return reject(ActionBlockReason::MISSING_BUFF);
        if (a.resource != INVALID_SLOT && !weapon_free_cost && ResourceAt(s, a.resource) < a.cost &&
            (a.free_cost == INVALID_SLOT || !Stacks(s, a.free_cost)))
        {
            return reject(ActionBlockReason::QIDIAN, ResourceAt(s, a.resource), a.cost, a.resource);
        }
        if (pending_ != INVALID_SLOT && a.allows_during(pending_)) {
            // These instant, independent buttons keep the current channel clock and captured state.
            if (!bypass_cooldown_aura) StartCooldown(e, slot, d.cooldown);
            if (d.gcd) {
                const auto lock = std::max(a.lock, StanceTime(s, d.gcd)) + data_->config.delay;
                s.gcd_ready_at[group] = s.now + lock;
                e.Log().RecordGcd(s.now, group, s.now + lock);
                e.Timers().Arm(gcd_[group], lock);
            }
            const bool saved_crit = last_critical_;
            Apply(e, slot, data_->pre_cast[slot]);
            Apply(e, slot, data_->impacts[slot]);
            Apply(e, slot, data_->post_cast[slot]);
            last_critical_ = saved_crit;
            return true;
        }
        if (pending_ != INVALID_SLOT) {
            if (!IsForceCast(line.command)) {
                return reject(s.casting_skill != INVALID_SLOT ? ActionBlockReason::CHANNELING : ActionBlockReason::PREPARING,
                              (s.casting_skill != INVALID_SLOT ? s.skill_casting_at : s.skill_prepare_at)[pending_] - s.now,
                              0,
                              pending_);
            }
            const bool releasing_same_charge = pending_ == slot && data_->actions[pending_]->release_charged;
            if constexpr (E::debug_enabled) {
                e.NoteChannelInterrupt(pending_);
            }
            if (data_->actions[pending_]->release_charged) {
                if (completed_pulses_) OnTarget(e, cast_target_, [&] { Apply(e, pending_, data_->post_cast[pending_]); });
                if (finish_cd_) StartCooldown(e, pending_, finish_cd_);
                const auto swing = data_->actions[pending_]->defer_swing;
                if (deferred_swing_due_ >= 0 && swing != INVALID_SLOT && Stacks(s, swing)) {
                    const auto next = std::max(s.now, deferred_swing_due_);
                    s.self_buff_tick_at[swing] = next;
                    e.Timers().ArmAt(timers_[swing].tick, next);
                    e.Log().RecordBuff(s.now, false, swing, s.self_buff_expires_at[swing], next, Stacks(s, swing));
                }
            }
            CastState(e, pending_, 0, data_->actions[pending_]->pulses > 1);
            pending_ = INVALID_SLOT;
            e.Timers().Cancel(cast_);
            if (releasing_same_charge) return true;
        }
        tick_t cd = a.stance_cooldown ? StanceTime(s, d.cooldown) : a.hasted_cd ? Hasted(d.cooldown) : d.cooldown;
        cd = std::max(0, cd - data_->cooldown_reduction[slot]);
        if (a.cooldown_aura != INVALID_SLOT && Stacks(s, a.cooldown_aura)) {
            cd = a.aura_cooldown;
        }
        if (bypass_cooldown_aura || (a.free_cd != INVALID_SLOT && Stacks(s, a.free_cd))) {
            cd = 0;
        }
        captured_ = a.capture != INVALID_SLOT && Stacks(s, a.capture) > 0;
        const bool precast = a.precombat_cast && data_->config.precombat && !s.now && s.last_skill == INVALID_SLOT;
        const bool instant = precast || (a.instant_during_bypass && bypass_cooldown_aura) ||
            (a.instant != INVALID_SLOT && Stacks(s, a.instant) > 0) ||
            (a.alternate_instant != INVALID_SLOT && Stacks(s, a.alternate_instant) > 0) ||
            (a.instant_at && a.timing_resource != INVALID_SLOT && ResourceAt(s, a.timing_resource) >= a.instant_at &&
             (a.instant_threshold_aura == INVALID_SLOT || Stacks(s, a.instant_threshold_aura)));
        const int points   = a.timing_resource == INVALID_SLOT ? 0 : ResourceAt(s, a.timing_resource);
        empowered_channel_ = a.channel_buff != INVALID_SLOT && Stacks(s, a.channel_buff);
        int       pulses   = empowered_channel_   ? a.buff_pulses
                             : a.pulses_per_point ? std::clamp(points / a.points_per_pulse, 1, a.pulses)
                                                  : a.pulses;
        const int spacing  = a.empowered_spacing && points > 0 ? a.empowered_spacing : a.spacing;
        channel_steps_ =
            a.channel_cost_step ? std::min(a.max_cost_steps, (ResourceAt(s, a.resource) - a.cost) / a.channel_cost_step) : 0;
        pulses                 += channel_steps_ * a.extra_pulses;
        const auto cast_time    = a.pulses > 1 ? spacing : d.cast_time;
        channel_pulses_         = pulses;
        const bool distributed  = !a.fixed_cast_time && (a.channel_buff != INVALID_SLOT || a.distribute_pulses);
        channel_duration_       = distributed ? StanceTime(s, spacing * pulses) : Hasted(a.channel_duration);
        cast_origin_ = s.target_distance;
        channel_start_          = s.now;
        const auto delay =
            instant             ? 0
            : channel_duration_ ? ChannelOffset(a, 1)
            : a.fixed_cast_time ? cast_time
                                : a.stance_cast ? StanceTime(s, cast_time) : Hasted(cast_time);
        finish_cd_ = 0;
        if (a.cooldown_on_finish && delay) {
            finish_cd_ = cd;
            cd         = 0;
        }
        StartCooldown(e, slot, cd);
        if (d.gcd && !precast) {
            const auto gcd              = alternate_group ? d.gcd : a.ground_gcd ? Hasted(d.gcd) : StanceTime(s, d.gcd);
            const auto lock             = std::max(a.lock, gcd - data_->gcd_reduction[slot]) + data_->config.delay;
            s.gcd_ready_at[group] = s.now + lock;
            e.Log().RecordGcd(s.now, group, s.now + lock);
            e.Timers().Arm(gcd_[group], lock);
        }
        Apply(e, slot, data_->pre_cast[slot]);
        if (delay) {
            cast_target_ = active_;
            if (const auto &area = data_->areas[slot]; area.mark_on_cast) {
                channel_recipients_ = 0;
                const auto victims = InRange(s, area, -1.);
                for (int i = 0; i < victims.size; ++i) channel_recipients_ |= 1u << victims.ids[i];
            }
            deferred_swing_due_ = -1;
            if (a.defer_swing != INVALID_SLOT && Stacks(s, a.defer_swing)) {
                auto &next = s.self_buff_tick_at[a.defer_swing];
                const tick_t resume = s.now + (a.release_charged ? delay * pulses : delay);
                if (next < resume) {
                    deferred_swing_due_ = next;
                    next = resume;
                    e.Timers().ArmAt(timers_[a.defer_swing].tick, next);
                    e.Log().RecordBuff(s.now, false, a.defer_swing, 0, next, Stacks(s, a.defer_swing));
                }
            }
            if (a.channel_cost_step) {
                ChangeResource(e, a.resource, -(a.cost + channel_steps_ * a.channel_cost_step));
            }
            if (a.refund_channel_point != INVALID_SLOT && Stacks(s,a.refund_channel_point)) ChangeResource(e,a.timing_resource,1);
            pending_       = slot;
            pulse_spacing_ = delay;
            completed_pulses_ = 0;
            pulses_left_   = pulse_limit > 0 ? std::min(pulses, pulse_limit) : pulses;
            const auto end = channel_duration_ ? ChannelOffset(a, pulses_left_) : delay * pulses_left_;
            CastState(e, slot, s.now + end, a.pulses > 1);
            e.Timers().Arm(cast_, delay);
        } else {
            last_critical_ = false;
            const int ticks = precast && a.release_charged ? pulses : 1;
            for (int i = 0; i < ticks; ++i) Apply(e, slot, data_->impacts[slot]);
            Apply(e, slot, data_->post_cast[slot]);
        }
        return true;
    }

    template<class E, class Callback>
    void OnTarget(E &e, Slot owner, Callback callback)
    {
        if (owner == active_) {
            callback();
            return;
        }
        const auto saved = active_;
        Select(e.MutableState(), owner);
        const bool prior = std::exchange(e.Log().background_target, true);
        callback();
        e.Log().background_target = prior;
        Select(e.MutableState(), saved);
    }

    template <class E>
    void OnTimer(E &e, TimerHandle h, Timer)
    {
        // A switch changes the next button, not a readied spell or ongoing channel.
        // Resolve the complete impact (including DOT applications) on its original target.
        if (h.kind == TimerKind::SKILL_CASTING && pending_ != INVALID_SLOT && cast_target_ != active_) {
            OnTarget(e, cast_target_, [&] { DispatchTimer(e, h); });
            return;
        }
        const bool aura = h.kind == TimerKind::BUFF_INTERVAL || h.kind == TimerKind::BUFF_DURATION;
        if (!targets_.empty() && aura) {
            const auto &a = book().auras[h.slot];
            if (a.target) return OnTarget(e, h.owner, [&] { DispatchTimer(e, h); });
            if (a.lock_target) {
                const auto owner = timers_[h.slot].placed_target;
                if (owner != INVALID_SLOT && e.GetState().now < data_->config.encounter.targets[owner].leave)
                    return OnTarget(e, owner, [&] { DispatchTimer(e, h); });
            }
        }
        DispatchTimer(e, h);
    }

    template<class E>
    void DispatchTimer(E &e, TimerHandle h)
    {
        auto      &s    = e.MutableState();
        const auto slot = h.slot;
        switch (h.kind) {
            case TimerKind::SKILL_COOLDOWN:
            {
                Recharge(e, slot);
                break;
            }
            case TimerKind::FIELD:
                while (!delayed_.empty() && delayed_.top().frame == s.now) {
                    const auto event = delayed_.top();
                    delayed_.pop();
                    if (event.effect == book().pursuit_hit && event.sequence < cancelled_before_[event.target]) continue;
                    OnTarget(e, event.target, [&] {
                        if (event.locked) StrikeOne(e,event.effect,event.rank,{},1,0);
                        else Strike(e,event.effect,event.rank,{},1,0,event.placement);
                    });
                }
                if (!delayed_.empty()) {
                    e.Timers().ArmAt(delayed_timer_, delayed_.top().frame);
                }
                break;
            case TimerKind::TARGET_CHANGE:
            {
                const bool was_distant = s.target_distance > data_->distant_threshold;
                if (h.target) ChangeTarget(e, h);
                else timeline_.Dispatch(e, data_->config.target_events, [&](int damage) {
                    if (damage <= 3000) return;
                    if (data_->shoe_crit != INVALID_SLOT) SetAura(e, data_->shoe_crit, -1);
                    if (data_->shoe_overcome != INVALID_SLOT) SetAura(e, data_->shoe_overcome, -1);
                });
                // Process movement immediately, even between pulses or on a background target.
                if (pending_ != INVALID_SLOT && data_->areas[pending_].mark_on_cast) {
                    const auto &area = data_->areas[pending_];
                    const auto moved = h.target && h.slot != INVALID_SLOT ? h.owner : active_;
                    const double position = moved == active_ ? s.target_distance : targets_[moved].distance;
                    if (position > area.radius + 1e-8) channel_recipients_ &= ~(1u << moved);
                }
                if (book().pursuit_hit != INVALID_SLOT) {
                    const Slot moved = h.target && h.slot != INVALID_SLOT ? h.owner : active_;
                    const double distance = moved == active_ ? s.target_distance : targets_[moved].distance;
                    if (distance > book().pursuit_limit) {
                        cancelled_before_[moved] = delay_sequence_;
                        const auto bonus = book().pursuit_bonus;
                        if (bonus != INVALID_SLOT && timers_[bonus].placed_target == moved)
                            SetAura(e, bonus, -Stacks(s, bonus));
                    }
                }
                const auto tether = book().tether;
                if (tether != INVALID_SLOT && Stacks(s, tether)) {
                    const auto target = timers_[tether].placed_target;
                    const double distance = target == active_ ? s.target_distance : targets_[target].distance;
                    if (distance > book().tether_range || (!targets_.empty() && s.now >= data_->config.encounter.targets[target].leave)) {
                        // Remaining-time refunds must run before clearing the link timer.
                        Apply(e, INVALID_SLOT, data_->expires[tether]);
                        SetAura(e, tether, -Stacks(s, tether));
                    }
                }
                const bool distant = s.target_distance > data_->distant_threshold;
                if (data_->distant_target_aura != INVALID_SLOT && distant != was_distant)
                    SetAura(e, data_->distant_target_aura, 1, distant ? 0 : data_->distant_linger);
                break;
            }
            case TimerKind::RESOURCE_REGEN:
            {
                const auto &r = data_->resources[slot];
                ChangeResource(e, slot, r.regen);
                e.Timers().Arm(regeneration_[slot], r.regen_interval);
                break;
            }
            case TimerKind::BUFF_DURATION:
                SetAura(e, slot, -Stacks(s, slot));
                Apply(e, INVALID_SLOT, data_->expires[slot]);
                break;
            case TimerKind::BUFF_INTERVAL:
            {
                const auto &a = book().auras[slot];
                auto       &t = timers_[slot];
                if (!Stacks(s, slot)) {
                    break;
                }
                if (data_->dot_effects[slot] != INVALID_SLOT && t.remaining > 0) {
                    const int stacks = Stacks(s, slot);
                    if (book().hits[data_->dot_effects[slot]].fixed_equipment_damage) {
                        EquipmentHit(e, data_->dot_effects[slot]);
                    } else if (a.separate_stack_hits) {
                        for (int i = 0; i < stacks; ++i) {
                            Strike(e, data_->dot_effects[slot], 1, t.snapshot, 1);
                        }
                    } else {
                        Strike(e, data_->dot_effects[slot], 1, t.snapshot, stacks);
                    }
                    --t.remaining;
                }
                if (!t.pending_pulses.empty()) t.pending_pulses.erase(t.pending_pulses.begin());
                t.last_pulse = s.now;
                pulse_origin_ = t.placed_at;
                const double position = a.aimed_pulse ? t.placed_at : s.target_distance;
                if (!a.pulse_range || ((a.aimed_pulse || Present(s.now)) &&
                    std::abs(position - timers_[a.pulse_origin].placed_at) <= a.pulse_range + 1e-8))
                    Apply(e, INVALID_SLOT, data_->pulses[slot]);
                pulse_origin_ = -1.;
                if (!Stacks(s, slot)) {
                    break;
                }
                auto      &tick    = (a.target ? s.target_buff_tick_at : s.self_buff_tick_at)[slot];
                const auto expires = (a.target ? s.target_buff_expires_at : s.self_buff_expires_at)[slot];
                if (a.accelerating_field) {
                    // Carry fractional frames across pulses (e.g. 8 / 3). Unpushed blades
                    // expire before their last tick, pushed blades include the end frame.
                    const int rate = Stacks(s, slot);
                    const int interval = data_->base_intervals[slot] + t.interval_remainder;
                    tick = s.now + std::max(1, interval / rate);
                    t.interval_remainder = interval % rate;
                    if (rate == 1 && tick == expires) tick = 0;
                } else {
                    tick = a.scheduled_pulses ? (t.pending_pulses.empty() ? 0 : t.pending_pulses.front()) : s.now + PulseInterval(s, slot);
                }
                if (tick && (data_->dot_effects[slot] == INVALID_SLOT || t.remaining > 0) && (!expires || tick <= expires)) {
                    e.Timers().ArmAt(t.tick, tick);
                } else {
                    tick = 0;
                }
                e.Log().RecordBuff(s.now, a.target, slot, expires, tick, Stacks(s, slot));
                break;
            }
            case TimerKind::SKILL_CASTING:
            {
                const auto casting = pending_;
                if (casting == INVALID_SLOT) {
                    break;
                }
                const auto &a  = *data_->actions[casting];
                last_critical_ = false;
                pulse_origin_ = cast_origin_;
                Apply(e, casting, data_->impacts[casting]);
                pulse_origin_ = -1.;
                ++completed_pulses_;
                if (--pulses_left_ > 0) {
                    if (channel_duration_) {
                        const int  index = completed_pulses_ + 1;
                        const auto elapsed = ChannelOffset(a, index);
                        e.Timers().ArmAt(cast_, channel_start_ + elapsed);
                    } else {
                        e.Timers().Arm(cast_, pulse_spacing_);
                    }
                } else {
                    if (a.finisher != INVALID_SLOT && completed_pulses_ == channel_pulses_) {
                        Strike(e, a.finisher, channel_steps_ + 1);
                    }
                    Apply(e, casting, data_->post_cast[casting]);
                    if (finish_cd_) {
                        StartCooldown(e, casting, finish_cd_);
                    }
                    CastState(e, casting, 0, a.pulses > 1);
                    pending_ = INVALID_SLOT;
                }
                break;
            }
            default: break;
        }
    }
};

class DamageReducer
{
    Preparation                data_;
    std::vector<DamageFactors> factors_;

public:
    explicit DamageReducer(Preparation data) : data_(std::move(data)) { }

    void Setup(std::size_t capacity)
    {
        factors_.reserve(std::min<std::size_t>(capacity, data_->config.raid_full ? 256 : 64));
    }

    void Bind(const Rules &rules)
    {
        // A gain changes the config, never the version IDs. Reuse storage across fights.
        factors_.clear();
        for (const auto &stats : rules.Versions()) factors_.push_back(PrepareDamageFactors(data_->config, stats));
    }

    value_t Reduce(const DamageGrouping::Key &hit) const
    {
        return Damage(data_->config, hit, factors_.at(hit.snapshot_version), factors_.at(hit.live_version));
    }

    value_t Reduce(const DamageIntent &hit) const { return Reduce(DamageGrouping::MakeKey(hit)); }
};

struct Module
{
    using Rules                         = season50::Rules;
    using DamageReducer                 = season50::DamageReducer;
    using DamageGrouping                = season50::DamageGrouping;
    static constexpr bool replay_strain = true;
    static constexpr bool uses_surplus  = false;

    static auto Prepare(const Config &c) { return season50::Prepare(c); }
};
} // namespace JX3DPS::runtime::season50

namespace JX3DPS::runtime {
template <>
struct SimulationTraits<season50::Rules>
{
    static constexpr LogMode batch_log = LogMode::DAMAGE_ONLY;

    // Four ordered lists cover primary GCD and channel state. Keep the remaining
    // cooldown and aura checks beside the instruction to avoid traversing skill metadata.
    class MacroScan
    {
        static constexpr unsigned PrimaryGcd = 1, Busy = 2;
        struct Candidate
        {
            Pc   instruction;
            Slot cooldown  = INVALID_SLOT;
            Slot group     = INVALID_SLOT;
            Slot required  = INVALID_SLOT;
            Slot forbidden = INVALID_SLOT;

            bool Eligible(const State &state) const
            {
                return (cooldown == INVALID_SLOT || state.skill_ready_at[cooldown] <= state.now) &&
                       (group == INVALID_SLOT || state.gcd_ready_at[group] <= state.now) &&
                       (required == INVALID_SLOT || state.self_buff_stacks[required]) &&
                       (forbidden == INVALID_SLOT || !state.self_buff_stacks[forbidden]);
            }
        };
        static_assert(sizeof(Candidate) == 12);
        using Lists = std::array<std::vector<Candidate>, 4>;
        std::vector<Lists> sections_;

    public:
        void Prepare(const MacroProgram &program, const season50::Rules &rules)
        {
            const auto &data = rules.Data();
            sections_.resize(program.SectionCount());
            for (Pc section = 0; section < program.SectionCount(); ++section) {
                auto &lists = sections_[section];
                for (Pc i = program.First(section); i < program.Past(section); ++i) {
                    const auto &line = program.lines[i];
                    Candidate candidate{ i };
                    unsigned blocked = 0;
                    // Switches have no skill slot. Sequential commands must still
                    // stop the pass when the corresponding skill is unavailable.
                    if (line.command != Command::SWITCH && !IsSequential(line.command)) {
                        const auto slot = line.action_slot;
                        if (!data.enabled_actions[slot]) continue;
                        const auto &action = *data.actions[slot];
                        // Reject only definite failures. Cast still checks stack thresholds,
                        // target auras, execute exceptions and conditional cooldown bypasses.
                        const auto selfAura = [&](Slot aura) {
                            return aura != INVALID_SLOT && !data.config.book->auras[aura].target;
                        };
                        if (action.required_layers > 0 && action.execute_below < 0 && selfAura(action.required))
                            candidate.required = action.required;
                        if (selfAura(action.forbidden)) candidate.forbidden = action.forbidden;
                        if (action.bypass_cooldown_aura == INVALID_SLOT) candidate.cooldown = slot;
                        if (data.skills[slot].gcd && action.alternate_gcd_aura == INVALID_SLOT) {
                            if (action.gcd_group == 0) blocked |= PrimaryGcd;
                            else candidate.group = action.gcd_group;
                        }
                        if (action.check_gcd_group == 0) blocked |= PrimaryGcd;
                        else if (candidate.group == INVALID_SLOT) candidate.group = action.check_gcd_group;
                        if (!action.cast_while_channeling && !IsForceCast(line.command)) blocked |= Busy;
                    }
                    for (unsigned mode = 0; mode < lists.size(); ++mode) {
                        if (!(mode & blocked)) lists[mode].push_back(candidate);
                    }
                }
            }
        }

        const auto &Lines(const State &state, Pc section) const
        {
            const bool busy = state.preparing_skill != INVALID_SLOT || state.casting_skill != INVALID_SLOT;
            return sections_[section][(state.gcd_ready_at[0] > state.now ? PrimaryGcd : 0) | (busy ? Busy : 0)];
        }
    };
};
} // namespace JX3DPS::runtime
