#include "batch.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <exception>
#include <mutex>
#include <thread>

#include "src/class/common/runtime_rules.hpp"
#include "src/core/runtime/batch_statistics.hpp"
#include "src/core/runtime/skill_totals.hpp"
#include "src/engine/config_json.hpp"

#include "effects.hpp"
#include "formation.hpp"
#include "rotation.hpp"
#include "support.hpp"
#include "wufang.hpp"

using J = nlohmann::json;

namespace JX3DPS::runtime::season50 {
namespace arena {
struct TargetResist : LiveTeam
{
    int amount = 0;
    std::span<const uint8_t> roots;

    void Apply(tick_t, bool, Stats &stats) const override { stats.target_resist = amount; }

    int PollenAge(tick_t) const override { return -1; }
    bool Rooted(tick_t now) const override { return size_t(now) < roots.size() && roots[now]; }
};

struct AuraState
{
    int until = 0, start = 0, layers = 0, lock = 0, owner = 0;
};

constexpr int prayerPower(int key, int layers)
{
    return layers * (key == Sheng ? 41 : 27);
}

struct Receiver : LiveTeam
{
    std::array<AuraState, Num>                 buff{};
    std::array<std::array<AuraState, 25>, Num> providers{};
    int                                        expire = 0;

    // Only rescan sources of effects that changed, or whose winner expired.
    std::array<uint64_t, (Num + 63) / 64> dirty{};
    bool                                  changed = false;
    TargetResist                          baseline;
    bool Rooted(tick_t now) const override { return baseline.Rooted(now); }
    std::array<Stats, 6>                  strength{}, strengthWithSleeve{};

    void mark(int k)
    {
        dirty[k / 64] |= 1ULL << (k % 64);
        changed        = true;
    }

    std::array<unsigned, Num> sources{};
    std::array<bool, Num>     multiple{};

    void put(int k, int src, AuraState effect)
    {
        if (!multiple[k]) {
            // No fallback candidate. The absolute end already handles expiry.
            buff[k] = effect;
            return;
        }
        providers[k][src]  = effect;
        sources[k]        |= 1u << src;
        mark(k);
    }

    void combine(int at)
    {
        if (expire <= at) {
            expire = INT_MAX;
            for (int k = 0; k < Num; k++) {
                if (sources[k]) {
                    mark(k);
                }
            }
        }
        changed = false;
        for (size_t word = 0; word < dirty.size(); ++word) {
            auto &bitsToCheck = dirty[word];
            while (bitsToCheck) {
                const int k  = int(word) * 64 + std::countr_zero(bitsToCheck);
                bitsToCheck &= bitsToCheck - 1;
                auto &v      = buff[k];
                v            = {};
                for (auto bits = sources[k]; bits; bits &= bits - 1) {
                    int         src = std::countr_zero(bits);
                    const auto &a   = providers[k][src];
                    if (a.until <= at) {
                        sources[k] &= ~(1u << src);
                        continue;
                    }
                    expire = std::min(expire, a.until);
                    if (a.layers > v.layers || (a.layers == v.layers && a.until > v.until)) {
                        v = a;
                    }
                }
            }
        }
    }

    void Apply(tick_t now, bool physical, Stats &st) const override;

    // 衰减后按当前层数重新选来源。宏的层数、剩余时间与命中快照必须对应同一鼓。
    AuraState guard(int frame, int &next) const
    {
        AuraState best{};
        auto consider = [&](const AuraState &g) {
            if (frame >= g.until) {
                return;
            }
            const int half = g.start + 480;
            next           = std::min(next, frame < half ? std::min(half, g.until) : g.until);
            const int power = frame < half ? g.layers : g.layers / 2;
            if (power > best.layers || (power == best.layers && g.until > best.until)) {
                best = g;
                best.layers = power;
            }
        };
        if (!multiple[Gu]) {
            consider(buff[Gu]);
        } else {
            for (auto bits = sources[Gu]; bits; bits &= bits - 1) {
                consider(providers[Gu][std::countr_zero(bits)]);
            }
        }
        return best;
    }

    bool InMist(tick_t now) const override { return has(Mist, now); }
    int PollenAge(tick_t now) const override { return has(Piao, now) ? now - buff[Piao].start : -1; }

    mutable Slot consumedCrit = INVALID_SLOT;

    int TakeDirectCrit(tick_t now, Slot skill) const override
    {
        if (!has(BaGuard, now) || consumedCrit != INVALID_SLOT) {
            return 0;
        }
        consumedCrit = skill;
        return 2000;
    }

    Stats        sleeve{};
    std::array<Stats, 6> sleeveWithSpunk{};
    Slot         ownWind = INVALID_SLOT, ownField = INVALID_SLOT, ownWeak = INVALID_SLOT, ownThunder = INVALID_SLOT, ownSurge = INVALID_SLOT;
    const State *state = nullptr;

    // Own fields may carry talent-specific bonuses. An ally's field bridges
    // gaps without adding a second base modifier or copying those talents.
    bool native(int k, int macroFrame = -1) const
    {
        if (!state) {
            return false;
        }
        // A strike dispatched before a same-frame expiry still reads local
        // stacks. Only the upcoming macro pass must anticipate that expiry.
        if (k == Sui || k == Cang || k == Lei || k == Surge) {
            const auto slot = k == Lei ? ownThunder : k == Surge ? ownSurge : ownField;
            return slot != INVALID_SLOT && state->self_buff_stacks[slot] &&
                   (macroFrame < 0 || state->self_buff_expires_at[slot] > macroFrame);
        }
        const auto slot = k == Xu ? ownWeak : k == Feng ? ownWind : INVALID_SLOT;
        return slot != INVALID_SLOT && state->target_buff_stacks[slot] &&
               (macroFrame < 0 || state->target_buff_expires_at[slot] > macroFrame);
    }

    bool has(int k, int frame) const { return frame < buff[k].until; }
};

void Receiver::Apply(tick_t now, bool physical, Stats &st) const
{
    auto on = [&](int k) {
        return has(k, now);
    };
    if (on(Ding)) {
        st.strain_flat += buff[Ding].layers * 26;
    }
    const auto layers = [&](int k) {
        return on(k) ? buff[k].layers : 0;
    };
    st.strain_flat += std::max(prayerPower(Sheng, layers(Sheng)), prayerPower(Chao, layers(Chao)));
    if (on(Jiao)) {
        st.power += 51;
    }
    if (on(Xiu)) {
        Add(st, st.spunk_layers ? sleeveWithSpunk[st.spunk_layers] : sleeve);
    }
    if (on(Gu)) {
        int next        = INT_MAX;
        st.strain_flat += guard(now, next).layers * 34;
    }
    if (on(Piao)) {
        st.strain_flat += 10 * layers(Piao);
    }
    if (on(Han)) {
        st.strain_flat += 3 * layers(Han);
    }
    if (on(Jie)) {
        st.fragile += 21;
    }
    if (physical) {
        const bool own = native(Feng);
        if (on(Jing)) {
            st.shield_flat -= own ? 92 : 372;
        } else if (on(Feng) && !own) {
            st.shield_flat -= 280;
        }
        if (on(Po)) {
            st.target_shield_percent -= 102;
        }
        if (on(Xu)) {
            // 分山劲的目标修正已计入基础档，戍边只需补足差额。
            const int reduction = layers(Xu) == 2 ? 72 : 51;
            st.target_shield_percent -= reduction - (ownWeak != INVALID_SLOT ? 51 : 0);
        }
        if (on(Lei) && !native(Lei)) {
            st.attack += 51;
        }
        if (on(Surge) && !native(Surge)) {
            st.attack += 205;
            st.overcome += 205;
        }
        if (on(Sui) && !native(Sui)) {
            st.power += 100;
        }
    } else {
        if (on(Li)) {
            st.target_shield_percent -= 154;
        }
        if (on(Cang) && !native(Cang)) {
            st.power += 100;
        }
    }
    for (int k : { Zuo, Qiu, Meng, Zhen, Chan }) {
        if (on(k)) {
            st.strain_flat += buff[k].layers * (k < Zhen ? 7 : 5);
        }
    }
    st.target_resist  = std::max(0, baseline.amount - 102 * layers(MieYing));
    st.weapon_flat   += 23 * layers(ZangJian);
    st.damage        += 154 * layers(YanTian) + 62 * layers(DuanShi) + 51 * layers(PoZhen);
    st.power         += 150 * layers(WanLing);
    st.critical      += 500 * (layers(TianLuo) + layers(BaDao)) + 1000 * layers(WxGuard);
    if (physical) {
        st.attack        += 102 * layers(Ling) + 51 * layers(Ce) + 72 * layers(PengLai) +
                            205 * (layers(JcGuard) + layers(GbGuard)) + 102 * layers(CyGuard);
        st.critical      += 100 * layers(Chun) + 500 * layers(JingYu) + 2000 * layers(CjEvade) + 1000 * layers(LxGuard);
        st.power         += 20 * layers(Yun) + 100 * (layers(DaoZong) + layers(LxCrit)) + 205 * layers(PlGuard);
        st.overcome      += 153 * layers(CyCrit) + 306 * layers(GbCrit);
        st.overcome_flat += 150 * layers(GaiBang);
        if (on(TcStr)) {
            Add(st, (on(Xiu) ? strengthWithSleeve : strength)[layers(TcStr)]);
        }
    } else {
        st.attack += 21 * layers(YiJin) + 51 * (layers(BingXin) + layers(WuXiang) + layers(DjCrit)) + 205 * layers(QcGuard);
        st.critical +=
            100 * layers(QiChun) + 500 * layers(MoWen) + 1000 * layers(FenYing) + 2000 * (layers(BxEvade) + layers(DjGuard));
        st.overcome += 102 * (layers(DuJing) + layers(MwGuard)) + 307 * layers(BxCrit);
        st.power    += 200 * layers(FyCrit);
        st.damage   += 154 * layers(Root);
        if (on(YtCrit)) {
            st.attack += starAttack[layers(YtCrit) - 1];
        }
    }
    st.strain += 20 * (layers(TlCrit) + layers(JyStrain));
}

struct RaidRules : Rules
{
    using Rules::Rules;
    void *sink                    = nullptr;
    void (*success)(void *, Slot) = nullptr;
    bool        trackCastBoundary     = false;
    std::size_t castBegin         = 0;
    bool        allyReach         = true;
    Slot        missingTalent     = INVALID_SLOT;
    Slot        black = INVALID_SLOT, white = INVALID_SLOT, detonate = INVALID_SLOT;

    template <class E>
    bool Cast(E &e, const MacroLine &line)
    {
        const auto &state = e.GetState();
        if (line.action_slot == missingTalent) {
            if constexpr (E::debug_enabled) {
                e.RejectAction(ActionBlockReason::MISSING_TALENT);
            }
            return false;
        }
        if (!allyReach) {
            const auto spell = Data().skills[line.action_slot].name;
            if (spell == "上元点鬟" || spell == "宫" || spell == "商" || spell == "角" || spell == "握针" || spell == "提针" || spell == "长针")
            {
                if constexpr (E::debug_enabled) {
                    e.RejectAction(ActionBlockReason::DISTANCE);
                }
                return false;
            }
        }
        if (line.action_slot == detonate && state.self_buff_stacks[white] < 3 && state.self_buff_stacks[black] < 3) {
            if constexpr (E::debug_enabled) {
                e.RejectAction(ActionBlockReason::MISSING_BUFF);
            }
            return false;
        }
        if constexpr (requires { e.Log().Mutations(); }) {
            if (trackCastBoundary) {
                castBegin = e.Log().Mutations().size();
            }
        }
        bool ok = Rules::Cast(e, line);
        if constexpr (!E::debug_enabled) {
            if (ok && success) {
                success(sink, line.action_slot);
            }
        }
        return ok;
    }
};

} // namespace arena
} // namespace JX3DPS::runtime::season50

namespace JX3DPS::runtime {
template <>
struct SimulationTraits<season50::arena::RaidRules> : SimulationTraits<season50::Rules>
{
};
} // namespace JX3DPS::runtime

namespace JX3DPS::runtime::season50::arena {

struct Cast
{
    int              time, id, line;
    std::string_view action;
};

template <bool Detail>
struct Actor : Receiver
{
    SoloRotation           soloRotation;
    LinkedRotation         rotation;
    // Pointers refer either to this actor or to the read-only first party
    // retained by Run until every worker has joined.
    const LinkedRotation  *plan     = nullptr;
    const SoloRotation    *soloPlan = nullptr;
    LinkedRotation::Cursor cursor;
    bool                   learnSolo = false;
    using Sim                        = Simulation<RaidRules, Detail>;
    using Solo                       = Simulation<RaidRules, false, false, LogMode::DAMAGE_ONLY>;
    std::unique_ptr<Solo>             solo;
    bool                              publishes = false;
    std::array<bool, Num>             observed{};
    std::vector<int>                  watched;
    std::vector<int>                  auraKey;
    uint64_t                          seed = 0;
    std::vector<SkillTotals>          skills;
    int64_t                           total = 0;
    int64_t                           base  = 0;
    int                               id    = 0;
    bool                              dps = false, log = false, inspect = false, leader = false;
    bool                              tankHits = false;
    std::string                       code, name, sect;
    std::array<std::string, Num>      aliases;
    std::array<int, Num>              mask{}, stacks{};
    std::array<int, Num>              lines{};
    Book                              b;
    Slot                              first = 0;
    std::unique_ptr<Sim>              sim;
    CompiledMacro                     compiled;
    std::vector<Cast>                *casts;
    std::vector<Send>                *queue;
    J                                 supportLog = J::array();
    int                               poisonRank = 0;
    SkillTotals                       poisonTotals{};
    J                                 poisonHits   = J::array();
    int                               personalMask = 0, nearMask = 0, mask15 = 0;
    int                               pollenMax = 0;
    std::shared_ptr<Prepared>         live;
    Slot                              common      = INVALID_SLOT;
    Slot                              qibao      = INVALID_SLOT;
    bool                              groupNeedle = false;
    J                                 debug = J::array(), linked = J::array();
    std::array<bool, Num>             matched{};
    std::size_t                       mutations = 0;
    std::array<std::string_view, Num> sourceName{};
    Actor                            *criticalOwner = nullptr;
    std::array<int, Num>              readyAt{};
    int                               lingRefreshEnd = 0;
    const Reaction                   *reaction       = nullptr;
    std::array<Slot, 3>               stances{ INVALID_SLOT, INVALID_SLOT, INVALID_SLOT };
    uint64_t                          roundSeed = 0;
    std::array<unsigned, Num>         rolls{};
    int                               nextLing      = 0;
    int                               lastSkillLine = 0;

    // Each effect consumes its own sequence. Removing another publisher cannot
    // advance these draws or the rotation's RNG.
    unsigned roll(int k, unsigned limit)
    {
        return IterationSeed(roundSeed ^ (0xD6E8FEB86659FD93ULL * (k + 1)), rolls[k]++) % limit;
    }

    unsigned drawSix()
    {
        unsigned available = (1u << 25) - 1, picked = 0;
        for (unsigned i = 0; i < 6; ++i) {
            unsigned bits = available;
            for (auto n = roll(FenYing, 25 - i); n > 0; --n) {
                bits &= bits - 1;
            }
            const auto pick  = bits & (0u - bits);
            available       ^= pick;
            picked          |= pick;
        }
        return picked;
    }

    void proc(int k, int who, std::string_view skill)
    {
        if (mask[k]) {
            queue->push_back({ id, k, spans[k], 0, skill, who });
        }
    }

    void hit(int frame, const DamageIntent &h)
    {
        const auto note     = b.skills[h.skill].name;
        const bool physical = b.hits[h.skill].physical;
        if (mask[Ling] && note == "乱天狼" && lines[Ling] && frame != nextLing) {
            send(Ling, spans[Ling], lines[Ling], note);
            nextLing = frame;
        }
        if (mask[ZhongHe] && note == "无方中和") {
            const auto &stats = sim->GetRules().Versions().at(h.snapshot_version);
            const int   rank  = wufang::rank(PrepareDamageFactors(live->config, stats));
            queue->push_back({ id, ZhongHe, spans[ZhongHe], lastSkillLine, note, 0, rank });
        }
        if (criticalOwner && criticalOwner->mask[Root] && Rooted(frame)) {
            criticalOwner->proc(Root, id, note);
        }
        if (h.outcome != RollResult::DOUBLE) {
            return;
        }
        // 在阵法进入冷却前区分直接命中与持续伤害。惊羽的无双和神机分别判定。
        const bool direct = !b.hits[h.skill].ticks;
        if (criticalOwner && direct && physical && criticalOwner->mask[JyStrain]) {
            criticalOwner->proc(JyStrain, id, note);
        }
        if (criticalOwner && criticalOwner->reaction) {
            const auto &r = *criticalOwner->reaction;
            const bool matchesSchool = r.school == School::Any || (r.school == School::Physical) == physical;
            if (matchesSchool && (direct || !r.directOnly)) {
                criticalOwner->proc(r.key, id, note);
            }
        }
        if (mask[MoWen] && musicalNote(note)) {
            proc(MoWen, id, note);
        }
    }

    value_t consumePoison(int frame, const DamageIntent &trigger)
    {
        const auto &a        = live->config.attributes;
        const auto &snapshot = sim->GetRules().Versions().at(trigger.live_version);
        Stats       stats{ .damage   = a.damage_percent,
                           .pve      = a.pve_percent,
                           .ignore   = a.ignore_shield,
                           .strain   = a.strain_percent,
                           .fragile  = live->config.target.vulnerable,
                           .overcome = a.overcome_percent };
        Apply(frame, false, stats);
        // Character saves expose only one penetration rating. Use it as the
        // proxy for poison, with the live equipment rating but no physical-only
        // 丐帮 mark. Team vulnerability and mitigation use the poison school.
        stats.overcome_flat =
            snapshot.overcome_flat - (has(GaiBang, frame) && b.hits[trigger.skill].physical ? 150 * buff[GaiBang].layers : 0);
        stats.strain_flat   = snapshot.strain_flat;
        stats.strain_rating = snapshot.strain_rating;
        const auto factors  = PrepareDamageFactors(live->config, stats);
        const auto damage   = wufang::damage(poisonRank, roll(ZhongHe, wufang::spread(poisonRank)), factors);
        poisonTotals.Add(damage, RollResult::HIT);
        if constexpr (Detail) {
            poisonHits.push_back({ frame, id, wufang::name, damage, 0, poisonRank });
        } else {
            total += damage;
        }
        return damage;
    }

    void incoming(int who, std::string_view action)
    {
        if (action == "闪避") {
            for (int k : { BxEvade, CjEvade }) {
                proc(k, who, action);
            }
            return;
        }
        for (int k : { TgBlock, CyGuard }) {
            proc(k, who, action);
        }
        if (action == "被会心") {
            for (int k : { JcGuard, QcGuard, DjGuard, GbGuard, MwGuard, PlGuard, LxGuard, WxGuard, BaGuard, YtGuard }) {
                proc(k, who, action);
            }
        }
    }

    // Committed only after every actor has acted. These are positive grants,
    // not a skill spend. Preserve the resource cap and the derived mana ratio.
    int refund(int k, int at)
    {
        auto &s    = sim->MutableState();
        int   slot = 0, value = 1;
        switch (k) {
            case CjQi: value = 3; break;
            case JcQi:
            case QcQi: value = 2; break;
            case WuXin:
            case JyJi: value = 10; break;
            case WfMp:
            case LsMp:
                slot  = 1;
                value = live->resources[1].high / 100;
                break;
            case TgBlock:
                slot  = 1;
                value = 5;
                break;
            case BaEnergy:
                for (int n = 0; n < 3; ++n) {
                    if (stances[n] != INVALID_SLOT && s.self_buff_stacks[stances[n]]) {
                        slot = n;
                    }
                }
                break;
            default: break;
        }
        const auto &r       = live->resources.at(slot);
        auto       &balance = slot == 0 ? s.qidian : slot == 1 ? s.energy : s.rage;
        const int   cap =
            r.high + (r.capacity_aura == INVALID_SLOT ? 0 : r.capacity_per_stack * s.self_buff_stacks[r.capacity_aura]);
        const int restored = std::clamp(cap - balance, 0, value);
        if (restored) {
            balance += restored;
            if (r.mana) {
                s.mana = double(balance) / r.high;
            }
            if constexpr (Detail) {
                sim->Log().RecordResources(at, s.qidian, s.energy, s.rage);
            }
        }
        return restored;
    }

    int                spendingKey    = -1;
    Slot               pendingCost    = INVALID_SLOT; // Skill that will actually pay, not its resource pool.
    int                volleyLine     = 0;
    std::size_t        spendingCursor = 0;
    std::array<int, 3> balances{};

    // A cast-time debit can occur just before another cast in the same frame.
    // Read up to the next action boundary before replacing the pending source.
    void readSpending(std::size_t end)
    {
        const auto &changes = sim->Log().Mutations();
        for (; spendingCursor < end; ++spendingCursor) {
            const auto &v = changes[spendingCursor];
            if (v.kind != MutationKind::RESOURCES) {
                continue;
            }
            const std::array<int, 3> next{ v.a, v.b, v.c };
            if (pendingCost != INVALID_SLOT && v.slot == pendingCost) {
                const auto resource = live->actions[pendingCost]->resource;
                if (resource < next.size() && next[resource] < balances[resource]) {
                    // 机关注能与主动付费使用同一资源。暴雨要等本次引导首跳才发布阵法。
                    if (spendingKey == TianLuo && sourceName[TianLuo] == "暴雨梨花针")
                        volleyLine = lines[TianLuo];
                    else
                        send(spendingKey, spans[spendingKey], lines[spendingKey], sourceName[spendingKey]);
                    pendingCost = INVALID_SLOT;
                }
            }
            balances = next;
        }
    }

    static void observer(void *context, const MacroObservation &o)
    {
        auto &self = *static_cast<Actor *>(context);
        if (o.instruction >= self.compiled.source.size()) {
            return;
        }
        auto line = int(self.compiled.source[o.instruction].line);
        if (self.inspect && self.debug.size() < 45000) {
            self.debug.push_back({ o.frame,
                                   line,
                                   o.phase == DebugPhase::CONDITION ? 1 : 0,
                                   o.result,
                                   int(o.action.reason),
                                   self.sim->GetState().qidian,
                                   self.sim->GetState().energy,
                                   self.sim->GetState().rage });
        }
        if (self.log && o.phase == DebugPhase::CONDITION) {
            if (!o.condition) {
                self.matched.fill(false);
            }
            const auto &ins       = self.compiled.program.lines[o.instruction];
            const auto &condition = self.compiled.program.conditions[ins.condition_begin + o.condition];
            if (o.result && o.actual > 0 && (condition.kind == ValueKind::BUFF_STACKS || condition.kind == ValueKind::BUFF_DURATION) &&
                condition.slot >= self.first && condition.slot < self.first + Num)
            {
                self.matched[condition.slot - self.first] = true;
            }
        }
        if (o.phase != DebugPhase::ACTION || !o.result || o.skipped) {
            return;
        }
        auto l = self.compiled.program.lines[o.instruction];
        if (l.command == Command::SWITCH || l.action_slot == INVALID_SLOT) {
            return;
        }
        auto n = self.b.Catalog().ActionName(l.action_slot);
        if (self.log && l.condition_count) {
            for (int k = 0; k < Num; k++) {
                if (self.matched[k]) {
                    self.linked.push_back({ o.frame, self.id, line, n, k });
                }
            }
        }
        self.matched.fill(false);
        self.success(l, n, line, o.frame);
    }

    void success(const MacroLine &l, std::string_view n, int line, int frame)
    {
        // A heal finishing before the next macro line can share its frame.
        // Publish completed mutations before replacing their source and line.
        if (mask[Qiu] || mask[Meng]) readChanges(frame, sim->GetRules().castBegin);
        auto &self   = *this;
        auto  record = [&](int k) {
            self.lines[k]      = line;
            self.sourceName[k] = n;
        };
        constexpr std::string_view source[] = {
            "仙王蛊鼎", "朝圣言", "号令三军", "逐云寒蕊", "乘龙箭", "寒啸千军", "戒火斩",
            "龙吟",     "盾飞",   "韦陀献杵", "撼如雷",   "龙吟",   "左旋右转", "彼针",
            "宫",       "盾挡",   "大狮子吼", "碎星辰",   "破苍穹"
        };
        for (int k = 0; k < Ling; k++) {
            if (self.mask[k] && source[k] == n) {
                record(k);
            }
        }
        if (n == "灭" && self.code == "axzy") {
            record(Feng);
        }
        if (self.log) {
            self.casts->push_back({ frame, self.id, line, n });
        }

        if (self.code == "tl" && n == "龙吟") {
            record(Feng);
        }
        if (self.code == "xs" && n == "拿云式") {
            record(Li);
        }
        if (self.code == "lj") {
            if (n == "落子无悔") {
                record(Jiao);
            }
            if (n == "提针" || n == "长针" || n == "握针" || n == "落子无悔") {
                record(Qiu);
            }
        }
        if (self.code == "xz" && (n == "商" || n == "角")) {
            record(Meng);
        }
        if (n == "破阵乐") record(PoZhen);
        if (n == "逐云寒蕊") record(Mist);
        if (n == "婆罗门") {
            record(Xiu);
        }
        if (n == "朝圣言") {
            record(Chao);
        }
        if (!self.dps && self.log) {
            const auto &st = self.sim->GetState();
            self.supportLog.push_back(
                { frame, "cast", n, line, st.qidian, st.energy, st.rage, st.skill_ready_at[l.action_slot], st.skill_energy[l.action_slot], st.gcd_ready_at[0] });
        }
        auto push = [&](int k) {
            self.send(k, spans[k], line, n);
        };
        if (self.code == "axzy" && n == "撼如雷") {
            push(Lei);
            record(Surge);
            if (self.leader) {
                push(Ce);
            }
        }
        if (self.leader) {
            lastSkillLine = line;
            if (mask[Ling] && n == "乱天狼") {
                record(Ling);
            }
            if (mask[ZangJian] && n == "莺鸣柳") {
                push(ZangJian);
            }
            if (mask[FenYing] && n == "驱夜断愁") {
                push(FenYing);
            }
            if (mask[WanLing] && (n == "弛风鸣角" || n == "没石饮羽")) {
                push(WanLing);
            }
            if (mask[YanTian] && (n == "起水卦" || n == "起火卦") && roll(YanTian, 2)) {
                push(YanTian);
            }
            if (mask[DuanShi] && n == "引窍") {
                push(DuanShi);
            }
            if (mask[MieYing] && n == "灭影追风") {
                push(MieYing);
            }
            if (mask[Chun] && buildQi(n)) {
                push(Chun);
            }
            if (self.code == "fsj" && n == "绝刀") {
                push(Yun);
            }
            if (spendingKey >= 0) {
                const auto *action = live->actions[l.action_slot];
                if (action && action->cost > 0 && action->resource != INVALID_SLOT) {
                    readSpending(sim->GetRules().castBegin);
                    pendingCost = l.action_slot;
                    record(spendingKey);
                }
            }
            if (mask[YiJin] && dragonClaw(n)) {
                push(YiJin);
            }
            if (mask[DuJing] && n == "蝎心") {
                // 蝎毒替换为瞬发挂毒，没有直接伤害。普通蝎心（含蛇悉瞬发）等实际命中。
                if (live->skills[l.action_slot].cast_time == 0) push(DuJing);
                else record(DuJing);
            }
            if (mask[BingXin] && n == "剑气长江") {
                push(BingXin);
            }
            if (mask[JingYu] && n == "追命箭") {
                record(JingYu);
            }
            if (mask[GaiBang] && n == "龙战于野") {
                push(GaiBang);
            }
            if (mask[QiChun] && n == "两仪化形") {
                push(QiChun);
            }
            if (mask[WuXiang] && n == "勾线") {
                push(WuXiang);
            }
        }
    }

    void send(int k, int len, int line, std::string_view skill)
    {
        if (len > 0 && mask[k]) {
            queue->push_back({ id, k, len, line, skill, 0, 0, (k == Sheng || k == Chao) ? 16 : 0 });
        }
    }

    void setup(const J                         &in,
               int                              duration,
               int                              debugId,
               bool                             full,
               unsigned                         baselineMask,
               const std::array<unsigned, Num> &incoming,
               const Actor                     *source,
               bool                             compile,
               std::vector<Cast>               &history,
               std::vector<Send>               &pending)
    {
        casts   = &history;
        queue   = &pending;
        id      = in.at("id");
        leader  = in.at("leader");
        inspect = debugId == id;
        log     = full;
        code    = in.at("code");
        name    = in.at("name");
        sect    = in.at("sect");
        for (const auto &entry : in.at("out")) {
            int k        = entry[0];
            mask.at(k)   = entry[1];
            stacks.at(k) = entry[2];
        }
        auto original   = Find(code);
        dps             = original != nullptr;
        const auto &opt = in.at("opt");
        personalMask    = in.value("focusMask", 0);
        nearMask        = in.value("nearMask", 0);
        mask15          = in.at("mask15");
        groupNeedle     = opt.value("flow", 0) != 0;
        // Fourth-tier crit effects target the leader. Check the squad, including
        // JingYu's separately switchable strain grant, before enabling tank hits.
        const bool tank = code == "tl" || code == "mz" || code == "tg" || code == "xs";
        tankHits = tank && ((incoming[JyStrain] & nearMask) || std::ranges::any_of(reactions, [&](const Reaction &r) {
            return incoming[r.key] & nearMask;
        }));
        b               = dps ? *original : support(code, name, sect, opt, tankHits);
        first           = b.buffs.size();
        for (Slot i = 0; i < first; i++) {
            const auto n = b.buffs[i].name;
            if (code == "axzy" && n == "破风") {
                ownWind = i;
            }
            if (code == "axzy" && n == "撼如雷") {
                ownThunder = i;
            }
            if (code == "axzy" && n == "激雷" && std::ranges::contains(in.at("config").at("talents"), J("激雷"))) {
                ownSurge = i;
            }
            if (code == "fsj" && n == "虚弱") {
                ownWeak = i;
            }
            if ((code == "tx" && n == "碎星辰") || (code == "zxg" && n == "破苍穹")) {
                ownField = i;
            }
        }
        auto src = in.at("macro").get<std::string>();
        if (src.find("团·") != std::string::npos) {
            for (int k = 0; k < Num; k++) {
                aliases[k] = "团·" + std::string(names[k]);
                b.buffs.push_back({ 0, aliases[k], 0, 0, 100 });
                b.buff_aliases.push_back(aliases[k]);
                b.auras.push_back({});
            }
        }
        Config cfg = dps ? engine::Scenario(code) : Config{};
        cfg.book   = &b;
        if (!dps) {
            cfg.attributes = b.default_attributes;
            for (const auto field : b.talents) {
                if (opt.value(std::string(field), 1)) {
                    cfg.talents.emplace_back(field);
                }
            }
        }
        in.at("config").get_to(cfg);
        cfg.raid_full = false;
        cfg.permanents.erase("阵法");
        auto [program, errors] = MacroCompiler::Compile(src, CatalogMacroOptions(b.Catalog(), true));
        if (!errors.empty()) {
            throw std::invalid_argument("第 " + std::to_string(errors[0].line) + " 行 · " + errors[0].message);
        }
        if (program.program.lines.empty()) {
            throw std::invalid_argument("宏缺少施放指令");
        }
        compiled                = std::move(program);
        auto       grouped      = cfg;
        int        majorBonus   = 0;
        const auto formation    = in.value("formation", std::string{});
        const auto reach        = CastReach::FromFormation(formation);
        const bool hasFormation = (dps && ApplyFormation(grouped, formation, majorBonus)) || reach.active();
        live                    = std::make_shared<Prepared>(*Prepare(grouped, true, majorBonus));
        // A mixed party can gain range even when its attack-type bonus is inapplicable.
        live->cast_reach        = reach;
        pollenMax               = live->raid_pollen_damage;
        if (dps) {
            auto       &att   = live->config.attributes;
            const auto &info  = b.info;
            const auto  major = live->effective_major;
            const int boostedMajor = live->major_with_sleeve;
            auto        delta = [&](int k) {
                return boostedMajor * k / 1024 - major * k / 1024;
            };
            auto flat = [&](std::string_view n, int k) {
                return n == info.major ? (boostedMajor * k / 100 - major * k / 100) : 45 * k / 100;
            };
            bool phys  = info.damage == "Physics";
            auto power = phys ? "力道" : "元气", crit = phys ? "身法" : "根骨";
            sleeve.attack_flat        = flat(power, 19);
            sleeve.class_attack_flat  = delta(info.attack_from_major);
            sleeve.overcome_flat      = flat(power, 6) + delta(info.overcome_from_major);
            auto plus                 = att;
            sleeve.critical_rating_bonus = flat(crit, 25) + delta(info.crit_from_major);
            plus.crit                += sleeve.critical_rating_bonus;
            sleeve.critical           = CriticalBasisPoints(plus) - CriticalBasisPoints(att);
            if (code == "tlgd") {
                // Only the difference from the local tier is missing when 袖气 arrives.
                for (int n = 1; n <= 5; ++n) {
                    const auto before = SpunkBonus(major, n, info);
                    const auto after = SpunkBonus(boostedMajor, n, info);
                    auto &v = sleeveWithSpunk[n];
                    v = sleeve;
                    v.critical += after.critical - before.critical;
                    v.overcome_flat += after.overcome_flat - before.overcome_flat;
                    v.attack_flat += after.attack_flat - before.attack_flat;
                    v.class_attack_flat += after.class_attack_flat - before.class_attack_flat;
                }
            }
            if (mask[TcStr]) {
                const auto strengthBonus = [&](int base, int layers) {
                    const int boosted = base + base * 10 * layers / 1024;
                    const auto delta = [&](int rate) { return boosted * rate / 1024 - base * rate / 1024; };
                    return Stats{.overcome_flat = boosted * 6 / 100 - base * 6 / 100 + delta(info.overcome_from_major),
                                 .attack_flat = boosted * 19 / 100 - base * 19 / 100,
                                 .class_attack_flat = delta(info.attack_from_major)};
                };
                for (int i = 1; i <= 5; ++i) {
                    strength[i] = strengthBonus(major, i);
                    strengthWithSleeve[i] = strengthBonus(boostedMajor, i);
                }
            }
        }
        baseline.amount = (in.value("resist", 0) * 1024 + 50) / 100;
        for (const auto &r : reactions) {
            if (mask[r.key]) {
                reaction = &r;
            }
        }
        RaidRules rules(live, this);
        spendingKey         = mask[TianLuo] ? TianLuo : mask[BaDao] ? BaDao : -1;
        rules.trackCastBoundary = spendingKey >= 0 || mask[Qiu] || mask[Meng];
        // Apply ally range checks only to directed heals.
        rules.allyReach     = (code != "xz" && code != "lj" && code != "ys") || personalMask != 0;
        if (!dps && !opt.value("talentAction", 1)) {
            const std::string_view spell =
                code == "tl"   ? (opt.value("pozhen", 0) ? "破阵乐" : "号令三军")
                : code == "tg" ? "寒啸千军"
                : code == "ys" ? "左旋右转"
                : code == "bt" ? "仙王蛊鼎"
                : code == "lj" ? "落子无悔"
                               : "";
            for (auto slot : b.castable) {
                if (b.skills[slot].name == spell) {
                    rules.missingTalent = slot;
                }
            }
        }
        for (Slot k = 0; k < first; k++) {
            if (mask[BaEnergy]) {
                if (b.buffs[k].name == "秀明尘身") {
                    stances[0] = k;
                }
                if (b.buffs[k].name == "松烟竹雾") {
                    stances[1] = k;
                }
                if (b.buffs[k].name == "雪絮金屏") {
                    stances[2] = k;
                }
            }
            if (b.buffs[k].name == "共鸣") {
                common = k;
            }
            if (code == "xs" && opt.value("qibao", 0) && b.buffs[k].name == "拿云") qibao = k;
            if (b.buffs[k].name == "黑子") {
                rules.black = k;
            }
            if (b.buffs[k].name == "白子") {
                rules.white = k;
            }
        }
        if (code == "lj" || code == "xs") {
            for (auto slot : b.castable) {
                if (b.skills[slot].name == "落子无悔") {
                    rules.detonate = slot;
                }
                if (b.skills[slot].name == "拿云式" && qibao == INVALID_SLOT) rules.missingTalent = slot;
            }
        }
        // Only the effects read by this macro need to wake an idle actor.
        auto watch = [&](int key) {
            if (!observed[key]) {
                observed[key] = true;
                watched.push_back(key);
            }
        };
        for (const auto &condition : compiled.program.conditions) {
            if (condition.kind != ValueKind::BUFF_STACKS && condition.kind != ValueKind::BUFF_DURATION) {
                continue;
            }
            if (condition.target || condition.slot < first || condition.slot >= first + Num) {
                continue;
            }
            const int key = condition.slot - first;
            watch(key);
            if (key == Mist) live->mist_alias = condition.slot;
            if (key == Feng) {
                watch(Jing);
            }
            if (key == Sheng) {
                watch(Chao);
            }
            if (key == Chao) {
                watch(Sheng);
            }
        }
        // tbuff:虚弱 reads the original target slot. Wake on external changes
        // without writing a synthetic self-buff if no aliases were declared.
        if (ownWeak != INVALID_SLOT &&
            std::ranges::any_of(compiled.program.conditions,
                                [&](const auto &condition) { return condition.target && condition.slot == ownWeak; }))
        {
            observed[Xu] = true;
        }
        publishes = std::ranges::any_of(mask, [](int m) { return m != 0; });
        auraKey.resize(first, -1);
        for (int i = 0; i < first; ++i) {
            for (int k = 0; k < Num; ++k) {
                if (mask[k] && b.buffs[i].name == names[k] && (k < Ling || (k >= Chao && k <= Jiao) || k == Surge || k == PoZhen || k == Mist)) {
                    auraKey[i] = k;
                }
            }
        }
        if constexpr (!Detail) {
            // Only external changes that affect stats are replayable. If
            // a teammate can change the rotation itself, keep running the
            // original scheduler, including delayed buffs and resources.
            const auto receives = [&](int k) {
                return incoming[k] & (1u << (id - 1));
            };
            const bool dependent =
                qibao != INVALID_SLOT || receives(Mist) || !watched.empty() || observed[Xu] || (reaction && isRefund(reaction->key)) || mask[TgBlock] ||
                mask[YanTian] || mask[YtGuard] || mask[BaGuard] || mask[Meng] || mask[ZhongHe] || receives(ZhongHe) ||
                (ownWind != INVALID_SLOT && (receives(Feng) || receives(Jing))) ||
                (ownThunder != INVALID_SLOT && receives(Lei)) || (ownSurge != INVALID_SLOT && receives(Surge)) ||
                (ownField != INVALID_SLOT && (receives(Sui) || receives(Cang))) || (ownWeak != INVALID_SLOT && receives(Xu));
            if (source && source->plan) {
                plan = source->plan;
                cursor.attach(*plan);
            }
            if (compile && !dependent && live->adaptive_crit == INVALID_SLOT && live->belt_low == INVALID_SLOT &&
                live->shoe_proc == INVALID_SLOT && live->wrist_proc == INVALID_SLOT)
            {
                rotation.recording = true;
                rules.CaptureLocalSnapshots(rotation.snapshots);
            }
            if (publishes) {
                rules.sink    = this;
                rules.success = [](void *ptr, Slot slot) {
                    auto &a = *static_cast<Actor *>(ptr);
                    a.success(MacroLine{ .action_slot = slot }, a.b.Catalog().ActionName(slot), 1, a.state->now);
                };
            }
        }
        if constexpr (!Detail) {
            // With all exchange disabled a tank or healer cannot affect the
            // paired damage totals. Only output roles need a reference fight.
            if (source) {
                soloPlan = source->soloPlan;
            }
            learnSolo = compile;
            if (dps && !soloPlan && (baselineMask & (1u << (id - 1)))) {
                const bool targetEffects = baseline.amount || !baseline.roots.empty();
                RaidRules reference(hasFormation ? Prepare(cfg, targetEffects) : live, targetEffects ? &baseline : nullptr);
                solo = std::make_unique<Solo>(compiled.program, std::move(reference), duration * 5 + 128, duration * 14 + 512);
            }
        }
        seed = in.at("seed").get<uint64_t>();
        skills.resize(b.skills.size());
        if (plan) {
            return;
        }
        sim = std::make_unique<Sim>(compiled.program,
                                    std::move(rules),
                                    dps ? duration * 5 + 128 : tankHits && Detail ? duration + 64 : 64,
                                    Detail ? (dps ? duration * 14 + 512 : duration * 6 + 256) : 4096);
        if constexpr (Detail) {
            sim->SetDebugObserver(observer, this);
        }
        state = &sim->GetState();
    }

    void reset(int ticks, uint64_t iteration)
    {
        dirty          = {};
        changed        = false;
        expire         = INT_MAX;
        sources        = {};
        buff           = {};
        lines          = {};
        mutations      = 0;
        readyAt        = {};
        lingRefreshEnd = 0;
        if (multiple[Zuo]) {
            providers[Zuo] = {};
        }
        roundSeed                = seed + iteration * 1000000007ULL;
        rolls                    = {};
        nextLing                 = -1;
        lastSkillLine            = 0;
        pendingCost              = INVALID_SLOT;
        volleyLine               = 0;
        live->raid_pollen_damage = pollenMax;
        const auto initial       = IterationSeed(roundSeed, 0);
        if constexpr (!Detail) {
            if (plan) {
                cursor.reset(initial);
                return;
            }
        }
        sim->Start(ticks, initial);
    }

    void process(int frame)
    {
        if (changed || expire <= frame) {
            combine(frame);
        }
        auto &s      = sim->MutableState();
        consumedCrit = INVALID_SLOT;
        if (ownWeak != INVALID_SLOT) {
            if (s.external_target_expires_at.empty()) {
                s.external_target_expires_at.resize(s.target_buff_stacks.size());
            }
            s.external_target_expires_at[ownWeak] = buff[Xu].until;
        }
        if (has(Piao, frame)) {
            live->raid_pollen_damage = pollenMax * buff[Piao].layers / 100;
        }
        int nextChange = observed[Xu] && has(Xu, frame) ? buff[Xu].until : INT_MAX;
        if (!watched.empty()) {
            for (int k : watched) {
                if (has(k, frame)) {
                    nextChange = std::min(nextChange, buff[k].until);
                }
                s.self_buff_stacks[first + k] = has(k, frame) && !native(k, frame) ? buff[k].layers : 0;
                if (k == Xu && has(k, frame) && buff[k].layers == 2) s.self_buff_stacks[first + k] = 2;
                int until = buff[k].until;
                if (k == Gu && has(k, frame)) {
                    const auto drum = guard(frame, nextChange);
                    s.self_buff_stacks[first + k] = drum.layers;
                    until = drum.until;
                }
                if (k == Mist && frame < sim->GetRules().MistReady())
                    s.self_buff_stacks[first + k] = 0;
                if (k == Feng && has(Jing, frame)) {
                    s.self_buff_stacks[first + k] = 0;
                }
                if (k == Chao && has(Sheng, frame) &&
                    prayerPower(Sheng, buff[Sheng].layers) >= prayerPower(Chao, buff[Chao].layers))
                {
                    s.self_buff_stacks[first + k] = 0;
                }
                if (k == Sheng && has(Chao, frame) &&
                    prayerPower(Chao, buff[Chao].layers) > prayerPower(Sheng, buff[Sheng].layers))
                {
                    s.self_buff_stacks[first + k] = 0;
                }
                s.self_buff_expires_at[first + k] = s.self_buff_stacks[first + k] ? until : 0;
            }
        }
        const auto before = sim->Log().Intents().size();
        if (spendingKey >= 0) {
            spendingCursor = sim->Log().Mutations().size();
            balances       = { s.qidian, s.energy, s.rage };
        }
        const auto baseHaste = live->haste;
        if (has(YtGuard, frame)) {
            live->haste += 102. / 1024.;
        }
        sim->RunFrame();
        // 场地未结束时，允许只写隐匿条件的宏在两秒后再次被唤醒。
        if (observed[Mist]) {
            const auto ready = sim->GetRules().MistReady();
            if (frame < ready && ready < buff[Mist].until) nextChange = std::min(nextChange, ready);
        }
        if (nextChange < s.now) {
            sim->WakeBefore(nextChange);
        }
        live->haste = baseHaste;
        if (spendingKey >= 0) {
            readSpending(sim->Log().Mutations().size());
        }
        const auto &newHits = sim->Log().Intents();
        if (newHits.size() > before && (criticalOwner || mask[MoWen] || mask[Ling] || mask[ZhongHe] || mask[DuJing] || mask[JingYu] || volleyLine)) {
            for (auto i = before; i < newHits.size(); ++i) {
                if (volleyLine && b.skills[newHits[i].skill].name == "暴雨梨花针") {
                    send(TianLuo, spans[TianLuo], volleyLine, "暴雨梨花针");
                    volleyLine = 0;
                }
                // 回放直接复用首场记录的发布事件。被打断的读条没有主段，也就没有阵法增益。
                if (mask[DuJing] || mask[JingYu]) {
                    const int key = mask[DuJing] ? DuJing : JingYu;
                    if (lines[key] && b.skills[newHits[i].skill].name == sourceName[key]) {
                        send(key, spans[key], lines[key], sourceName[key]);
                    }
                }
                hit(frame, newHits[i]);
            }
        }
        if (newHits.size() > before) {
            for (int k : { ZhongHe, BaGuard }) {
                if (!has(k, frame)) {
                    continue;
                }
                for (auto i = before; i < newHits.size(); ++i) {
                    const auto &h = newHits[i];
                    if ((k == BaGuard && h.skill != consumedCrit) || b.hits[h.skill].ticks || b.hits[h.skill].fixed_equipment_damage)
                    {
                        continue;
                    }
                    auto      &effect = buff[k];
                    const auto amount = k == ZhongHe ? consumePoison(frame, h) : 0;
                    queue->push_back({ effect.owner, k, 0, 0, b.skills[h.skill].name, id, 0, amount });
                    effect.until = frame + 1;
                    break;
                }
            }
        }
        if constexpr (!Detail) {
            if (rotation.recording) {
                rotation.recordHits(b, sim->Log().Intents());
            }
            for (const auto &hit : sim->Log().Intents()) {
                auto damage  = sim->GetRules().Reduce(hit);
                total       += damage;
                skills[hit.skill].Add(damage, hit.outcome);
            }
            if (!publishes) {
                sim->Log().Clear();
                return;
            }
        }
        readChanges(frame, sim->Log().Mutations().size());
        if constexpr (!Detail) {
            sim->Log().Clear();
            mutations = 0;
        }
    }

    void readChanges(int frame, std::size_t end)
    {
        const auto &changes = sim->Log().Mutations();
        for (; mutations < end; mutations++) {
            const auto &v = changes[mutations];
            if (!dps && log) {
                if (v.kind == MutationKind::CASTING || v.kind == MutationKind::PREPARE) {
                    supportLog.push_back({ frame, "prepare", b.skills[v.slot].name, v.a });
                }
                if (v.kind == MutationKind::GCD) {
                    supportLog.push_back({ frame, "gcd", v.slot, v.a });
                }
                if (v.kind == MutationKind::RESOURCES) {
                    supportLog.push_back({ frame, "resource", v.a, v.b, v.c });
                }
                if (v.kind == MutationKind::SKILL_COOLDOWN) {
                    supportLog.push_back({ frame, "cd", b.skills[v.slot].name, v.a });
                }
                if (v.kind == MutationKind::SKILL_ENERGY) {
                    supportLog.push_back({ frame, "charge", b.skills[v.slot].name, v.a });
                }
                if (v.kind == MutationKind::BUFF && v.slot < first) {
                    supportLog.push_back({ frame, "aura", b.buffs[v.slot].name, v.c, v.a });
                }
            }
            if (v.kind == MutationKind::CASTING && code == "mz" && b.skills[v.slot].name == "朝圣言" && !v.c && !v.a) {
                for (int k : { Sheng, Chao }) {
                    if (mask[k] && lines[k]) {
                        queue->push_back({ id, k, 0, lines[k], sourceName[k], 0, 0, 16 });
                    }
                }
            }
            if (v.kind != MutationKind::BUFF || v.slot >= first) {
                continue;
            }
            const int k = auraKey[v.slot];
            if (k >= 0) {
                if (!lines[k] || (k == Lei && code == "axzy")) {
                    continue;
                }
                if (v.c <= 0) {
                    if (k == Cang || k == Sui || k == Ding || k == Sheng || k == Chao) {
                        queue->push_back({ id, k, 0, lines[k], sourceName[k] });
                    }
                    continue;
                }
                // A shared copy of a personal aura cannot outlive its source by one frame.
                const int len = k == PoZhen ? v.a - frame :
                                nativePriority(k) || k == Jing ? v.a - (frame + 1) : spans[k];
                send(k, len, lines[k], sourceName[k]);
            }
        }
    }
};

// The union is accumulated in integer frames per receiver. A cancellation
// can trim only the still-live tail of an interval. Jing overrides Feng.
struct Coverage
{
    std::array<int, 25> end{};
    int64_t             frames       = 0;
    int64_t             applications = 0;

    void add(int i, int a, int b)
    {
        auto &last = end[i];
        if (a == b && last > a) {
            frames -= last - a;
            last    = a;
            return;
        }
        frames += std::max(0, b - std::max(last, a));
        last    = std::max(last, b);
    }
};

struct Interval
{
    int begin, end;
};

struct Track
{
    int      from, key;
    Coverage coverage;
    int      lastField = -1;
};

template <bool Detail>
struct Party
{
    using Member = Actor<Detail>;
    std::vector<Cast>                    history;
    std::vector<Send>                    queue;
    std::vector<std::unique_ptr<Member>> actors;
    std::vector<Track>                   tracks;
    int                                  ticks;
    std::array<std::array<int, Num>, 25> trackIndex{};
    std::vector<unsigned>                wake;
    unsigned                             outputMask = 0;
    // Source zero is a per-recipient union. Local formation keys deliberately
    // have no shared entry: identical formations in two parties are independent.
    std::array<int, Num>                 combined{};
    std::array<unsigned, Num>            eligible{};
    std::array<std::vector<int>, Num>    channels{};

    std::array<std::array<int, Num>, Detail ? 25 : 0> timerBlocks{};
    J                                                 emissions = J::array(), rejected = J::array();
    // Track per-recipient suppression independently of the cast log.
    std::array<std::vector<Interval>, 25>             jing, fortified;

    // Resolve native priority per recipient. Do not trim raw
    // emissions: the same publisher may still cover other recipients.
    struct Field
    {
        int row, targets, begin, end;
    };

    std::vector<Field>                    fields;
    std::array<int, 25>                   nativeKey{};
    std::array<std::vector<Interval>, 25> nativeSpans, surgeSpans;
    // A personal 撼如雷 lasts at least as long as the maximum encounter.
    std::array<int, 25>                   thunderStart{};
    J                                     effectiveFields = J::array();

    struct Prayer
    {
        int row, targets, begin, end, priority;
    };

    std::vector<Prayer> prayers;
    std::vector<int>    boundaries;
    J                   effectivePrayers = J::array();

    struct Mechanic
    {
        int         frame;
        std::string action;
        int         value;
    };

    std::vector<Mechanic>    mechanics;
    // The target's state is identical in the raid and in its unbuffed counterpart.
    std::vector<uint8_t>     roots;
    std::array<Member *, 25> owners{};

    explicit Party(const J &data, unsigned baselineMask = ~0u, const Party *source = nullptr, bool compile = true)
    {
        classified  = source || !compile;
        int seconds = data.at("sec").get<int>();
        if (seconds < 1 || seconds > 1800 || data.at("party").size() != 25) {
            throw std::invalid_argument("请检查人数与时长");
        }
        ticks = 16 * seconds;
        if (data.contains("mechanics")) {
            for (const auto &ev : data.at("mechanics")) {
                if (ev.at(1) == "定身") {
                    const int start = ev.at(0), duration = ev.at(2);
                    if (start < 0 || start >= ticks || duration < 1 || duration > ticks - start) {
                        throw std::invalid_argument("首领定身时段无效");
                    }
                    if (roots.empty()) roots.resize(ticks);
                    std::fill_n(roots.begin() + start, duration, 1);
                    continue;
                }
                mechanics.push_back({ ev.at(0), ev.at(1), ev.at(2) });
            }
            std::ranges::stable_sort(mechanics, {}, &Mechanic::frame);
        }
        wake.resize(ticks + 1);
        std::array<unsigned, Num> incoming{};
        for (const auto &member : data.at("party")) {
            for (const auto &out : member.at("out")) {
                incoming.at(out[0].get<int>()) |= out[1].get<unsigned>();
            }
        }
        for (const auto &member : data.at("party")) {
            auto p = std::make_unique<Member>();
            p->baseline.roots = roots;
            try {
                const auto *original = source ? source->actors.at(member.at("id").get<int>() - 1).get() : nullptr;
                p->setup(member, ticks, data.value("watch", 0), Detail, baselineMask, incoming, original, compile && !source, history, queue);
            } catch (const std::exception &e) {
                throw std::runtime_error(std::to_string(actors.size() + 1) + " 号位 · " + p->name + " · " + e.what());
            }
            actors.push_back(std::move(p));
        }
        std::ranges::sort(actors, {}, [](const auto &p) { return p->id; });
        for (int i = 0; i < 25; ++i) {
            auto &p = *actors[i];
            if (p.id != i + 1) {
                throw std::invalid_argument("成员编号无效");
            }
            nativeKey[i] = p.ownField != INVALID_SLOT  ? (p.code == "tx" ? Sui : Cang)
                           : p.ownWeak != INVALID_SLOT ? Xu
                           : p.ownWind != INVALID_SLOT ? Feng
                                                       : -1;
            if (p.dps) {
                outputMask |= 1u << i;
            }
            if (p.leader) {
                for (const auto &ally : actors) {
                    if (p.nearMask & (1 << (ally->id - 1))) {
                        owners[ally->id - 1] = &p;
                        if (ally->tankHits || (ally->dps && (p.reaction || p.mask[Root] || p.mask[JyStrain]))) {
                            ally->criticalOwner = &p;
                        }
                    }
                }
            }
            for (int k = 0; k < Num; ++k) {
                if (p.mask[k]) {
                    trackIndex[i][k] = static_cast<int>(tracks.size());
                    if (sharedEffect(k)) {
                        channels[k].push_back(int(tracks.size()));
                        eligible[k] |= p.mask[k];
                    }
                    tracks.push_back({ p.id, k, {} });
                }
            }
        }
        combined.fill(-1);
        for (int k = 0; k < Num; ++k) {
            if (channels[k].size() < 2) {
                continue;
            }
            for (auto &actor : actors) {
                actor->multiple[k] = true;
            }
            combined[k] = int(tracks.size());
            tracks.push_back({ 0, k, {} });
        }
    }

    void addCoverage(int idx, int who, int start, int end)
    {
        auto &t = tracks[idx];
        t.coverage.add(who, start, end);
        if (combined[t.key] < 0) {
            return;
        }
        auto &all = tracks[combined[t.key]].coverage;
        if (end != start) {
            all.add(who, start, end);
        } else if (all.end[who] > start) {
            // A cancellation removes only this source. Another provider may
            // already cover a shorter or longer tail.
            int last = start;
            for (int src : channels[t.key]) {
                last = std::max(last, tracks[src].coverage.end[who]);
            }
            all.frames   -= all.end[who] - last;
            all.end[who]  = last;
        }
    }

    // Retain original casts in emissions. Split coverage only at changes
    // of the active set, including early channel cancellation. A weaker
    // prayer can still reach other members, or resume after a stronger one.
    void resolvePrayers()
    {
        if (prayers.empty()) {
            return;
        }
        boundaries.clear();
        for (const auto &p : prayers) {
            boundaries.push_back(p.begin);
            boundaries.push_back(p.end);
        }
        std::ranges::sort(boundaries);
        std::ranges::sort(prayers, std::greater{}, &Prayer::priority);
        for (size_t n = 1; n < boundaries.size(); ++n) {
            const int start = boundaries[n - 1], end = boundaries[n];
            if (start == end) {
                continue;
            }
            int strong = 0, ordinary = 0;
            for (const auto &p : prayers) {
                if (p.begin > start || p.end <= start) {
                    continue;
                }
                const auto &track                         = tracks[p.row];
                const int   mask                          = p.targets & ~(track.key == Sheng ? ordinary : strong);
                (track.key == Sheng ? strong : ordinary) |= p.targets;
                for (unsigned bits = mask & outputMask; bits; bits &= bits - 1) {
                    addCoverage(p.row, std::countr_zero(bits), start, end);
                }
                if constexpr (Detail) {
                    if (mask) {
                        effectivePrayers.push_back({ track.from, track.key, start, end, mask });
                    }
                }
            }
        }
    }

    void cover(const Send &e, int recipients, int start, int until)
    {
        auto  idx  = trackIndex[e.from - 1][e.k];
        auto &stat = tracks[idx].coverage;
        if (e.duration && recipients) {
            ++stat.applications;
            if (combined[e.k] >= 0) {
                ++tracks[combined[e.k]].coverage.applications;
            }
        }
        if (e.k == Chao || e.k == Sheng) {
            if (!e.duration) {
                for (auto &p : prayers) {
                    if (p.row == idx && p.end > start) {
                        p.end = start;
                    }
                }
            } else if (recipients) {
                const int power = prayerPower(e.k, actors[e.from - 1]->stacks[e.k]);
                // The macro state also gives 圣浴明心 the tie.
                prayers.push_back({ idx, recipients, start, until, 2 * power + int(e.k == Sheng) });
            }
            return;
        }
        unsigned bits = (e.duration || isCharge(e.k) ? unsigned(recipients) : ~0u) & outputMask;
        if (nativePriority(e.k)) {
            if (e.k == Xu && actors[e.from - 1]->stacks[Xu] == 2) {
                for (auto dst = bits; dst; dst &= dst - 1) {
                    auto &spans = fortified[std::countr_zero(dst)];
                    if (spans.empty() || spans.back().end < start) spans.push_back({start, until});
                    else spans.back().end = std::max(until, spans.back().end);
                }
            }
            // These effects have a fixed recipient mask for each source.
            auto &last = tracks[idx].lastField;
            if (!e.duration) {
                if (last >= 0) {
                    fields[last].end = std::min(start, fields[last].end);
                }
            } else if (last >= 0 && fields[last].end >= start) {
                fields[last].end = until;
            } else if (bits) {
                last = int(fields.size());
                fields.push_back({ idx, int(bits), start, until });
            }
            return;
        }
        for (; bits; bits &= bits - 1) {
            int i = std::countr_zero(bits);
            addCoverage(idx, i, start, until);
            if (e.k == Jing) {
                auto &v = jing[i];
                if (v.empty() || v.back().end < start) {
                    v.push_back({ start, until });
                } else {
                    v.back().end = std::max(until, v.back().end);
                }
            }
        }
    }

    void wakeEarlier(int slot, int frame)
    {
        auto     &actor = *actors[slot];
        const int next  = actor.state->now;
        if (frame >= next) {
            return;
        }
        const unsigned bit  = 1u << slot;
        wake[next]         &= ~bit;
        actor.sim->WakeBefore(frame);
        wake[frame]  |= bit;
        auto &ranges  = nativeSpans[slot];
        if (!ranges.empty()) {
            ranges.back().end = std::min(ranges.back().end, frame);
        }
    }

    void commit(int frame)
    {

        // Resolve consumption before simultaneous reapplication. The queue
        // is in member order, which need not put the consumer first.
        const int start = frame + 1;
        for (const auto &e : queue) {
            if (isCharge(e.k) && !e.duration) {
                const int consumed = 1 << (e.triggeredBy - 1);
                cover(e, consumed, start, start);
                if (actors[e.triggeredBy - 1]->observed[e.k]) {
                    wakeEarlier(e.triggeredBy - 1, start);
                }
                if constexpr (Detail) {
                    for (auto it = emissions.rbegin(); it != emissions.rend(); ++it) {
                        if ((*it)[0] == e.from && (*it)[1] == e.k && (*it)[4] == consumed) {
                            (*it)[3] = start;
                            if (e.k == ZhongHe) {
                                (*it)[9]  = e.skill;
                                (*it)[11] = e.bonus;
                            } else {
                                (*it).push_back(e.skill);
                            }
                            break;
                        }
                    }
                }
                continue;
            }
        }
        // New effects become visible on the next frame.
        for (const auto &e : queue) {
            const int visible = start + e.delay;
            if (visible >= ticks || (isCharge(e.k) && !e.duration)) {
                continue;
            }
            auto &p          = *actors[e.from - 1];
            int   recipients = 0, locked = 0;
            int   targetMask = p.mask[e.k];
            // Cooldowns are scoped to one concrete publisher and one tier,
            // not to the attacker who happened to trigger it.
            if (e.duration || isRefund(e.k)) {
                if (e.k == Ling && visible >= p.lingRefreshEnd && p.lingRefreshEnd > 0 && visible < p.lingRefreshEnd + 120)
                {
                    continue;
                }
                if (e.k == Ling && visible >= p.lingRefreshEnd) {
                    p.lingRefreshEnd = visible + 40;
                }
                if (visible < p.readyAt[e.k]) {
                    if constexpr (Detail) {
                        ++timerBlocks[e.from - 1][e.k];
                    }
                    continue;
                }
                p.readyAt[e.k] = visible + lockouts[e.k];
            }
            if (isRefund(e.k)) {
                const int amount = p.refund(e.k, visible);
                if (amount) {
                    wakeEarlier(e.from - 1, visible);
                    ++tracks[trackIndex[e.from - 1][e.k]].coverage.applications;
                    if constexpr (Detail) {
                        emissions.push_back({ e.from, e.k, visible, visible, targetMask, 0, e.skill, amount, e.triggeredBy });
                    }
                }
                continue;
            }
            // Draw before filtering eligible schools. Tank, healer and physical
            // members occupy a slot even if their attacks gain no magic crit.
            int selected = 0;
            if (e.k == FenYing) {
                selected    = p.drawSix();
                targetMask &= selected;
            }
            if (e.k == Qiu) {
                if (e.skill == "落子无悔") {
                    targetMask &= p.mask15;
                } else if (e.skill == "彼针") {
                    if (!p.groupNeedle) {
                        targetMask &= p.nearMask;
                    }
                } else {
                    targetMask &= p.personalMask;
                }
            }
            if (e.k == Meng) {
                if (!p.personalMask) {
                    targetMask = 0;
                } else if (e.skill != "宫" || p.common == INVALID_SLOT || !p.state->self_buff_stacks[p.common]) {
                    targetMask &= p.personalMask;
                }
            }
            int granted = e.k == YtCrit ? 1 + int(p.roll(YtCrit, 10)) : p.stacks[e.k];
            int until   = std::min(ticks, visible + e.duration);
            if (granted <= 0) {
                continue;
            }
            for (unsigned bits = targetMask; bits; bits &= bits - 1) {
                const int slot   = std::countr_zero(bits);
                const int bit    = 1 << slot;
                auto     &target = actors[slot];
                auto     &effect = target->buff[e.k];
                if (isCharge(e.k)) {
                    if (effect.lock > visible) {
                        continue;
                    }
                    if (e.k == BaGuard && effect.until > visible) {
                        continue;
                    }
                    effect = { until, visible, 1, e.k == ZhongHe ? visible + 160 : 0, e.from };
                    if (e.k == ZhongHe) {
                        target->poisonRank = e.rank;
                    }
                    recipients |= bit;
                    if constexpr (Detail) {
                        emissions.push_back({ e.from, e.k, visible, until, bit, e.line, e.skill, 1, e.triggeredBy });
                        if (e.k == ZhongHe) {
                            auto &event = emissions.back();
                            event.push_back("");
                            event.push_back(e.rank);
                            event.push_back(0);
                        }
                    }
                    continue;
                }
                if ((e.k == Piao || e.k == Ding) && e.duration && effect.lock > visible) {
                    locked |= bit;
                    continue;
                }
                if (e.k == Ding && e.duration) {
                    effect.lock = visible + 1840;
                }
                if (e.k == Zuo) {
                    const auto &own = target->multiple[Zuo] ? target->providers[e.k][e.from - 1] : effect;
                    until           = std::min({ ticks, start + 1920, std::max(start, own.until) + 384 });
                }
                if (e.k == Piao) {
                    effect.lock = start + 800;
                }
                int n = granted;
                if (stackingFormation(e.k)) {
                    n       = std::min(5, 1 + (effect.until > start ? effect.layers : 0));
                    granted = n;
                }
                if (!stackingFormation(e.k) && e.k != Piao && e.k != Ding) {
                    target->put(e.k, e.from - 1, { until, start, n, 0 });
                } else if (e.k == Ding && !e.duration) {
                    if (effect.owner != e.from) {
                        continue;
                    }
                    effect.until = start;
                } else if (effect.until <= start || n >= effect.layers) {
                    effect.owner  = e.from;
                    effect.start  = start;
                    effect.until  = until;
                    effect.layers = n;
                }
                recipients |= bit;
            }
            for (unsigned bits = recipients; bits; bits &= bits - 1) {
                const int i = std::countr_zero(bits);
                if (actors[i]->observed[e.k]) {
                    wakeEarlier(i, start);
                }
            }
            cover(e, recipients, visible, until);
            if constexpr (!Detail) {
                continue;
            }
            if (isCharge(e.k)) {
                continue;
            }
            if (locked) {
                rejected.push_back({ e.from, e.k, visible, locked, e.line, e.skill });
            }
            if (!e.duration) {
                for (auto it = emissions.rbegin(); it != emissions.rend(); ++it) {
                    if ((*it)[0] == e.from && (*it)[1] == e.k && (*it)[3].template get<int>() > start) {
                        (*it)[3] = start;
                    }
                }
            } else if (recipients || selected) {
                emissions.push_back({ e.from, e.k, visible, until, recipients, e.line, e.skill, granted, e.triggeredBy });
                if (selected) {
                    emissions.back().push_back(selected);
                }
            }
        }
        queue.clear();
    }

    void simulate(uint64_t iteration)
    {
        for (auto &t : tracks) {
            t.coverage.end.fill(0);
            t.lastField = -1;
        }
        for (auto &v : fortified) v.clear();
        for (auto &v : jing) {
            v.clear();
        }
        fields.clear();
        thunderStart.fill(ticks);
        for (auto &v : surgeSpans) v.clear();
        for (auto &v : nativeSpans) {
            v.clear();
        }
        prayers.clear();
        wake[0] = (1u << 25) - 1;
        for (auto &p : actors) {
            p->reset(ticks, iteration);
        }
        auto event = mechanics.begin();
        for (int frame = 0; frame < ticks; ++frame) {
            while (event != mechanics.end() && event->frame == frame) {
                // 七宝取本人受击，与队长的阵法事件分别判定。随机序列随场次重置。
                auto &victim = *actors.at(event->value - 1);
                if (victim.qibao != INVALID_SLOT && event->action != "闪避" && victim.roll(Li, 100) < 35) {
                    wakeEarlier(event->value - 1, frame);
                    auto &n = victim.sim->MutableState().self_buff_stacks[victim.qibao];
                    n = std::min(3, n + 1);
                    victim.sim->Log().RecordBuff(frame, false, victim.qibao, 0, 0, n);
                }
                if (auto *owner = owners.at(event->value - 1)) {
                    owner->incoming(event->value, event->action);
                }
                ++event;
            }
            // Stable ID order within each frame, not thread or roster order.
            for (unsigned bits = std::exchange(wake[frame], 0u); bits; bits &= bits - 1) {
                int        i     = std::countr_zero(bits);
                auto      &a     = *actors[i];
                const auto begin = queue.size();
                if constexpr (!Detail) {
                    if (a.plan) {
                        if (a.changed || a.expire <= frame) {
                            a.combine(frame);
                        }
                        const int next = a.plan->execute(a, a.cursor, queue, frame, ticks);
                        if (next < ticks) {
                            wake[next] |= 1u << i;
                        }
                        continue;
                    }
                }
                a.process(frame);
                if (a.ownThunder != INVALID_SLOT && thunderStart[i] == ticks && a.native(Lei)) {
                    thunderStart[i] = frame;
                }
                if (a.ownSurge != INVALID_SLOT && !channels[Surge].empty() && a.native(Surge)) {
                    auto &ranges = surgeSpans[i];
                    const int end = a.state->self_buff_expires_at[a.ownSurge];
                    if (ranges.empty() || ranges.back().end < frame) ranges.push_back({frame, end});
                    else ranges.back().end = end;
                }
                if constexpr (!Detail) {
                    if (a.rotation.recording) {
                        a.rotation.recordFrame(frame, queue, begin);
                    }
                }
                const int key = nativeKey[i];
                if (key >= 0 && !channels[key].empty() && a.native(key)) {
                    // RunFrame leaves state.now at the next wake. No local
                    // timer, refresh or removal can intervene before then.
                    auto &ranges = nativeSpans[i];
                    if (!ranges.empty() && ranges.back().end == frame) {
                        ranges.back().end = a.state->now;
                    } else {
                        ranges.push_back({ frame, a.state->now });
                    }
                }
                wake[a.state->now] |= 1u << i;
            }
            if (!queue.empty()) {
                commit(frame);
            }
        }
        if constexpr (!Detail) {
            if (!classified) {
                classifyRotations();
            }
        }
        resolvePrayers();
        resolveFields();
    }

    bool classified = false;

    // Determine dependencies from the complete party before sharing the plan.
    // A fixed cast schedule can still generate random recipients, or a
    // reaction to a teammate's roll. Never treat those as fixed auras.
    void classifyRotations()
    {
        classified              = true;
        unsigned variablePollen = 0;
        for (auto &p : actors) {
            if (p->rotation.recording) {
                p->rotation.finish(p->sim->GetRules());
            }
            if (!p->rotation.ready) {
                variablePollen |= p->mask[Piao];
            }
        }
        // Pollen adds equipment hits. Its recipients need the normal
        // simulator unless every possible Pollen source is deterministic.
        for (auto bits = variablePollen; bits; bits &= bits - 1) {
            actors[std::countr_zero(bits)]->rotation = {};
        }

        for (int k = 0; k < Num; ++k) {
            unsigned affected = 0;
            for (const auto &p : actors) {
                if (!p->rotation.ready || k == FenYing || k == MoWen || k == Root || k == JyStrain ||
                    (p->reaction && p->reaction->key == k))
                {
                    affected |= p->mask[k];
                }
            }
            for (; affected; affected &= affected - 1) {
                auto &rotation = actors[std::countr_zero(affected)]->rotation;
                if (rotation.ready) {
                    rotation.variable.push_back(k);
                }
            }
        }
        for (auto &p : actors) {
            if (p->rotation.ready) {
                p->rotation.prepare(p->sim->GetRules());
                p->plan = &p->rotation;
                p->cursor.attach(*p->plan);
                p->sim.reset();
                p->state = nullptr;
            }
        }
    }

    void resolveFields()
    {
        for (auto [idx, targets, start, end] : fields) {
            const auto &track    = tracks[idx];
            const int   key      = track.key;
            int         fullMask = targets;
            for (unsigned bits = targets; bits; bits &= bits - 1) {
                const int i = std::countr_zero(bits);
                if (key == Lei && thunderStart[i] < end) {
                    fullMask &= ~(1 << i);
                    if (start < thunderStart[i]) {
                        addCoverage(idx, i, start, thunderStart[i]);
                        if constexpr (Detail) {
                            effectiveFields.push_back({ track.from, key, start, thunderStart[i], 1 << i });
                        }
                    }
                    continue;
                }
                const bool upgraded = key == Xu && actors[track.from - 1]->stacks[Xu] == 2;
                const bool local = key == Surge ? !surgeSpans[i].empty()
                                                : !upgraded && nativeKey[i] == key && !nativeSpans[i].empty();
                const auto &strong = key == Xu ? fortified[i] : jing[i];
                const bool armor = (key == Feng || (key == Xu && !upgraded)) && !strong.empty();
                if (!local && !armor) {
                    addCoverage(idx, i, start, end);
                    continue;
                }
                fullMask    &= ~(1 << i);
                auto record  = [&](int a, int b) {
                    if (a >= b) {
                        return;
                    }
                    addCoverage(idx, i, a, b);
                    if constexpr (Detail) {
                        effectiveFields.push_back({ track.from, key, a, b, 1 << i });
                    }
                };
                // Subtract the union of personal priority and stronger armor
                // reduction. Both lists are already in chronological order.
                const auto &own    = key == Surge ? surgeSpans[i] : nativeSpans[i];
                size_t      x = local ? 0 : own.size(), y = armor ? 0 : strong.size();
                int         cursor = start;
                while (cursor < end && (x < own.size() || y < strong.size())) {
                    const auto &block =
                        y == strong.size() || (x < own.size() && own[x].begin <= strong[y].begin) ? own[x++] : strong[y++];
                    if (block.begin >= end) {
                        break;
                    }
                    record(cursor, block.begin);
                    cursor = std::max(cursor, block.end);
                }
                record(cursor, end);
            }
            if constexpr (Detail) {
                if (fullMask && start < end) {
                    effectiveFields.push_back({ track.from, key, start, end, fullMask });
                }
            }
        }
    }

    // Consecutive iterations reuse the same participant's timers, action
    // tables and scratch buffers. Seeds are always absolute batch indices.
    void baseline(int start, int end)
    {
        for (auto &a : actors) {
            if (!a->solo && !a->soloPlan) {
                continue;
            }
            for (int i = start; i < end; ++i) {
                const auto seed = IterationSeed(a->seed + i * 1000000007ULL, 0);
                if (a->soloPlan) {
                    a->base += a->soloPlan->run(seed);
                } else {
                    a->solo->Start(ticks, seed);
                    a->solo->Run();
                    a->base += a->solo->TotalDamage();
                    if (a->learnSolo) {
                        a->learnSolo = false;
                        a->soloRotation.learn(*a->solo);
                        if (a->soloRotation.ready) {
                            a->soloPlan = &a->soloRotation;
                            a->solo.reset();
                        }
                    }
                }
            }
        }
    }

    J trace()
        requires Detail
    {
        constexpr bool full   = true;
        J              result = {
                         { "support",          J::object()                 },
                         { "locked",           std::move(rejected)         },
                         { "links",            J::array()                  },
                         { "casts",            J::array()                  },
                         { "emissions",        std::move(emissions)        },
                         { "effectivePrayers", std::move(effectivePrayers) },
                         { "effectiveFields",  std::move(effectiveFields)  },
                         { "events",           J::array()                  },
                         { "values",           J::array()                  }
        };
        for (auto &p : actors) {
            for (auto &event : p->linked) {
                result["links"].push_back(std::move(event));
            }
            if (p->inspect) {
                result["debug"] = std::move(p->debug);
            }
            if (!p->dps) {
                if (full) {
                    auto &rec      = result["support"][std::to_string(p->id)];
                    rec["log"]     = std::move(p->supportLog);
                    rec["names"]   = J::array();
                    rec["initial"] = J::array();
                    rec["caps"]    = J::array();
                    rec["skills"]  = J::array();
                    for (auto &r : p->b.resources) {
                        rec["names"].push_back(r.name);
                        rec["initial"].push_back(r.initial);
                        rec["caps"].push_back(r.high);
                    }
                    for (auto sl : p->b.castable) {
                        const auto &d = p->live->skills[sl];
                        auto       &a = *p->live->actions[sl];
                        if (d.name != "使用风腰坠") {
                            rec["skills"].push_back({ d.name, d.cooldown, d.gcd, d.cast_time, a.charges, a.pulses, a.spacing, a.cooldown_on_finish });
                        }
                    }
                }
                continue;
            }
            int64_t total = p->sim->TotalDamage([&](const DamageIntent &h, value_t amount) {
                if (full) {
                    result["events"].push_back({ h.frame, p->id, p->b.skills[h.skill].name, amount, h.outcome == RollResult::DOUBLE ? 1 : 0 });
                }
            });
            for (auto &hit : p->poisonHits) {
                result["events"].push_back(std::move(hit));
            }
            result["values"].push_back({ p->id, total + p->poisonTotals.damage });
        }
        result["timerBlocks"] = J::array();
        for (const auto &t : tracks) {
            if (t.from && timerBlocks[t.from - 1][t.key]) {
                result["timerBlocks"].push_back({ t.from, t.key, timerBlocks[t.from - 1][t.key] });
            }
        }
        for (auto c : history) {
            result["casts"].push_back({ c.time, c.id, c.line, c.action });
        }

        return result;
    }

    J summary(bool paired) const
    {
        J members = J::array(), coverage = J::array();
        for (auto &p : actors) {
            if (p->dps) {
                J skills = J::object();
                for (size_t i = 0; i < p->skills.size(); ++i) {
                    const auto &s = p->skills[i];
                    if (!s.count) {
                        continue;
                    }
                    auto &cell = skills[std::string(p->b.skills[i].name)];
                    if (cell.is_null()) {
                        cell = J::array({ 0, 0, 0 });
                    }
                    cell[0] = cell[0].get<int64_t>() + s.damage;
                    cell[1] = cell[1].get<int64_t>() + s.count;
                    cell[2] = cell[2].get<int64_t>() + s.critical;
                }
                if (p->poisonTotals.count) {
                    skills[wufang::name] = { p->poisonTotals.damage, p->poisonTotals.count, 0 };
                }
                members.push_back({ p->id, p->total, paired ? p->base : p->total, std::move(skills) });
            }
        }
        for (auto &t : tracks) {
            coverage.push_back({ t.from, t.key, t.coverage.frames, t.coverage.applications });
            if (!t.from) {
                coverage.back().push_back(std::popcount(eligible[t.key] & outputMask));
            }
        }
        return {
            { "members",  std::move(members)  },
            { "coverage", std::move(coverage) }
        };
    }
};
} // namespace JX3DPS::runtime::season50::arena

namespace JX3DPS::raid {
using runtime::season50::arena::Party;

Json Trace(const Json &request)
{
    Party<true> p(request);
    p.simulate(0);
    return p.trace();
}

static Json checkedTrace(const Party<false> &batch, const Json &request)
{
    auto first = Trace(request);
    for (const auto &row : first.at("values")) {
        int id = row.at(0);
        if (batch.actors[id - 1]->total != row.at(1).get<int64_t>()) {
            throw std::runtime_error("首场回放与统计不一致，请检查 " + std::to_string(id) + " 号成员");
        }
    }
    return first;
}

static void simulateIteration(Party<false> &batch, const Json &request, int i, Json &first)
{
    batch.simulate(i);
    if (i == 0) {
        first = checkedTrace(batch, request);
    }
}

struct BatchSession::Impl
{
    Json         request;
    Party<false> batch;

    Impl(Json input, unsigned baselineMask, bool compileRotations) :
        request(std::move(input)), batch(request, baselineMask, nullptr, compileRotations)
    {
    }
};

BatchSession::BatchSession(Json request, unsigned baselineMask, bool compileRotations) :
    state(std::make_unique<Impl>(std::move(request), baselineMask, compileRotations))
{
}

BatchSession::~BatchSession() = default;

Json BatchSession::RunBlock(int start, int count, bool paired)
{
    if (start < 0 || count < 1 || count > MaxRounds || start > MaxRounds - count) {
        throw std::invalid_argument("批次范围无效");
    }
    auto &batch = state->batch;
    for (auto &a : batch.actors) {
        a->total = a->base = 0;
        a->poisonTotals    = {};
        std::fill(a->skills.begin(), a->skills.end(), runtime::SkillTotals{});
    }
    for (auto &t : batch.tracks) {
        t.coverage = {};
    }
    Json first;
    for (int i = start; i < start + count; ++i) {
        simulateIteration(batch, state->request, i, first);
    }
    if (paired) {
        batch.baseline(start, start + count);
    }
    Json block = {
        { "stats", batch.summary(paired) }
    };
    if (start == 0) {
        block["first"] = std::move(first);
    }
    return block;
}

#ifndef __EMSCRIPTEN__
namespace {
void merge(Json &result, const Json &partial)
{
    if (result.is_null()) {
        result = partial;
        return;
    }
    for (size_t index = 0; index < partial.at("members").size(); ++index) {
        auto &m = partial.at("members")[index];
        auto &a = result.at("members").at(index);
        for (int j : { 1, 2 }) {
            a[j] = a[j].get<int64_t>() + m[j].get<int64_t>();
        }
        for (auto &[name, stats] : m.at(3).items()) {
            auto &s = a[3][name];
            if (s.is_null()) {
                s = stats;
            } else {
                for (int j = 0; j < 3; j++) {
                    s[j] = s[j].get<int64_t>() + stats.at(j).get<int64_t>();
                }
            }
        }
    }
    auto &tracks = result.at("coverage");
    for (size_t i = 0; i < tracks.size(); i++) {
        for (int j : { 2, 3 }) {
            tracks[i][j] = tracks[i][j].get<int64_t>() + partial.at("coverage")[i][j].get<int64_t>();
        }
    }
}
} // namespace

Json Run(const Json &request, int rounds, int workers, bool paired, Control &control, BaselineCache *cache)
{
    if (rounds < 1 || rounds > MaxRounds || workers < 1 || workers > 128) {
        throw std::invalid_argument("场数或线程数超出范围");
    }
    control.completed.store(0);
    const auto start           = std::chrono::steady_clock::now();
    workers                    = std::min(rounds, workers);
    unsigned      baselineMask = paired ? ~0u : 0u;
    BaselineCache pending;
    if (paired && cache) {
        Json roots = Json::array();
        for (const auto &event : request.value("mechanics", Json::array())) {
            if (event.at(1) == "定身") roots.push_back(event);
        }
        for (const auto &member : request.at("party")) {
            const int index = member.at("id").get<int>() - 1;
            if (index < 0 || index >= Size) {
                throw std::invalid_argument("成员编号无效");
            }
            // Include everything used by the solo path. Position, formation,
            // outgoing buffs and other players cannot affect that path.
            auto &slot = pending.entries[index];
            slot.key =
                Json::array({ rounds,
                              request.at("sec"),
                              member.at("code"),
                              member.at("seed"),
                              member.at("macro"),
                              member.at("config"),
                              roots,
                              member.value("resist", 0) })
                    .dump();
            if (slot.key == cache->entries[index].key) {
                baselineMask &= ~(1u << index);
                slot.damage   = cache->entries[index].damage;
            }
        }
    }
    // Compile once, before publishing immutable templates to workers.
    // A small batch does not amortize the recording or table construction.
    const bool                    compile = rounds >= std::max(4, workers * 2);
    Json                          totals, first;
    std::unique_ptr<Party<false>> source;
    if (control.cancel.load()) {
        return nullptr;
    }
    if (compile) {
        source = std::make_unique<Party<false>>(request, baselineMask);
        source->simulate(0);
        if (control.cancel.load()) {
            return nullptr;
        }
        if (baselineMask) {
            source->baseline(0, 1);
        }
        totals = source->summary(paired);
        control.completed.store(1, std::memory_order_relaxed);
    }
    std::atomic<int>   next{ compile ? 1 : 0 };
    std::mutex         lock;
    std::exception_ptr error;
    auto               work = [&](bool traceSource) {
        try {
            // The first iteration is immutable now. Build its detailed replay
            // on the calling thread while the other workers run iterations 1+.
            if (traceSource) {
                first = checkedTrace(*source, request);
            }
            Party<false> batch(request, baselineMask, source.get(), false);
            while (!control.cancel.load(std::memory_order_relaxed)) {
                const int chunk = std::clamp((rounds - next.load(std::memory_order_relaxed)) / (workers * 3), 1, 12);
                const int startIndex = next.fetch_add(chunk, std::memory_order_relaxed);
                if (startIndex >= rounds) {
                    break;
                }
                const int end = std::min(startIndex + chunk, rounds);
                for (int i = startIndex; i < end; ++i) {
                    if (control.cancel.load(std::memory_order_relaxed)) {
                        return;
                    }
                    simulateIteration(batch, request, i, first);
                }
                if (baselineMask && !control.cancel.load(std::memory_order_relaxed)) {
                    batch.baseline(startIndex, end);
                }
                control.completed.fetch_add(end - startIndex, std::memory_order_relaxed);
            }
            if (!control.cancel.load()) {
                auto            summary = batch.summary(paired);
                std::lock_guard guard(lock);
                merge(totals, summary);
            }
        } catch (...) {
            control.cancel.store(true);
            std::lock_guard guard(lock);
            if (!error) {
                error = std::current_exception();
            }
        }
    };
    {
        std::vector<std::jthread> pool;
        try {
            for (int i = 1; i < workers; i++) {
                pool.emplace_back(work, false);
            }
        } catch (...) {
            control.cancel.store(true);
            throw;
        }
        work(compile);
    }
    if (error) {
        std::rethrow_exception(error);
    }
    if (control.cancel.load()) {
        return nullptr;
    }
    if (paired && cache) {
        int reused = 0;
        for (auto &row : totals.at("members")) {
            const int index = row.at(0).get<int>() - 1;
            auto     &entry = pending.entries[index];
            if (baselineMask & (1u << index)) {
                entry.damage = row.at(2).get<int64_t>();
            } else {
                row[2] = entry.damage;
                ++reused;
            }
        }
        totals["reusedBaselines"] = reused;
        *cache                    = std::move(pending);
    }
    totals["first"]   = std::move(first);
    totals["rounds"]  = rounds;
    totals["workers"] = workers;
    totals["seconds"] = request.at("sec");
    totals["paired"]  = paired;
    totals["elapsed"] = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return totals;
}
#endif
} // namespace JX3DPS::raid
