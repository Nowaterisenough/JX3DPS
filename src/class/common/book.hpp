#pragma once

#include <array>
#include <map>
#include <memory>
#include <span>

#include "src/core/runtime/specialization.hpp"
#include "src/core/runtime/target_timeline.hpp"

namespace JX3DPS::runtime::season50 {

// All times are frames. Percent modifiers use 1024, critical chance uses 10000.
struct Attributes
{
    value_t attack_base = 10000, attack_by_class = 0, weapon = 0;
    value_t crit = 0, crit_power = 0, overcome = 0, strain = 0, surplus = 0, haste = 0;
    int     attack_percent = 0, overcome_percent = 0, haste_percent = 0, crit_basis_points = 0, crit_power_percent = 0,
            damage_percent = 0, strain_percent = 0, pve_percent = 0, ignore_shield = 0;
    int light_weapon_gap = 0; // 藏剑: heavy minus light mean weapon damage for the equipped pair.
};

struct Target
{
    int    level = 54, shield = 6592;
    double life = 1., distance = 4.;
    int    vulnerable = 0;
    bool operator==(const Target &) const = default;
};
// Index zero shares the existing target and flow macro. Other targets have
// their own timelines. Intervals use [start, end), in combat frames.
struct TargetTrack
{
    std::string name;
    value_t max_life = 10000000;
    tick_t enter = 0, leave = MaximumFlowFrame;
    Target initial;
    std::vector<TargetEvent> events;
};

struct TargetSwitch
{
    tick_t frame = 0;
    int index = 0;
};

enum class TeamEffect : int {
    Cauldron, HanXiao, ShengYu, Drums, Pollen, JiaoSu, ArmorBreak, LingXue, PengLai, YiJin,
    HanRuLei, PoFeng, JingFeng, JieHuo, ChaoSheng, ZhenFen, ShuKuang, HanChang, JiLei, NongMei, HongFa, Count
};
struct TeamWindow
{
    TeamEffect effect{};
    tick_t start = 0, length = 0, period = 0;
    bool enabled = true;

    bool operator==(const TeamWindow &) const = default;

    int Age(tick_t now) const
    {
        if (!enabled || now < start) return -1;
        const auto age = period > 0 ? (now - start) % period : now - start;
        return age < length ? age : -1;
    }
};
using JX3DPS::runtime::MaxEncounterTargets;

struct Encounter
{
    std::vector<TargetTrack> targets;
    std::vector<TargetSwitch> switches;
    std::vector<TeamWindow> windows;
};
struct Book;
struct Module;

struct Config
{
    using RuntimeModule = Module;
    const Book                        *book{};
    tick_t                             delay = 0;
    std::optional<int>                 initial_qidian;
    Attributes                         attributes;
    Target                             target;
    std::vector<TargetEvent>           target_events;
    std::vector<std::string>           talents;
    std::vector<std::string>           recipes;
    std::vector<std::string>           equipment;
    std::map<std::string, std::string> permanents;
    std::optional<int>                 base_major;
    bool                               precombat = false;
    bool                               raid_full = false;
    std::optional<int>                 gear_score;
    double                             player_life = 1.;
    Encounter                          encounter;

    bool HasAdaptiveOvercome() const
    {
        return std::ranges::contains(equipment, std::string_view{"见天心"}) ||
               std::ranges::contains(equipment, std::string_view{"无观冠·适应之力"});
    }
};

class EffectContext;

enum class Op
{
    Hit,
    LinkedHit,      // Strike the enemy remembered by the link, independent of current selection.
    HitRecipient,   // The aura already selected its victims at application.
    ApplyInArea,    // Apply a target aura without synthesizing a damage event.
    Aim,            // Lock the position for the next field pulse.
    HitsPerPoint,
    HitsPerStack,
    SpendStackGroups,
    RecordDistinct,
    SuppressCooldown,
    StackRankHit,
    StackStageHit,
    PulseHit,
    ProcHit,
    DelayedHit,
    Add,
    AddOnCrit,
    ResourceAura,
    ResourceStacks,
    Remove,
    Burst,
    AdvanceTicks,
    AdvanceAndRestartTicks,
    ManaQuarters,
    ExtraTick,
    Resource,
    ResourceHit,
    CycleHit,
    ResetCd,
    RollResetCd,
    ShortenCd,
    ExtendAura,
    ProlongOnCrit,
    ProlongAura,
    SpawnField,
    ExtendLatestField,
    AccelerateFields,
    AutoAttack,
    RetimePulse,
    BuildCharge,
    ChanceAura,
    ConvertStacks,
    ToggleAura,
    RemainingTimeHit,
    SpendCharge,
    CompressPeriodic,
    ShortenRemainingCd,
    ApproachTarget,
    RefreshExisting,
    ShortenGcd,
    ResetGcd,
    School,
};

struct Step
{
    Op               op;
    Slot             slot;
    int              amount    = 1;
    Slot             condition = INVALID_SLOT; // Active aura, optionally inverted.
    bool             absent    = false;
    std::string_view choice{}; // Talent or recipe gating this effect.
    Slot             extra    = INVALID_SLOT;
    Slot             resource = INVALID_SLOT;
    int              minimum = 0, maximum = 100;
    int              life_low = -1, life_high = 10000; // (low, high], in basis points
    bool             captured     = false;
    Slot             neutral_buff = INVALID_SLOT, neutral_dot = INVALID_SLOT;
    int              range        = 0;
    int              exact_stacks = 0;
    int              min_stacks   = 0;
    tick_t           duration     = 0;
    std::string_view other_choice{};
    Slot             repeat_aura = INVALID_SLOT;
    bool             empowered_channel = false;
    tick_t           minimum_aura_time = 0;
    unsigned         clear_repeated = 0; // Identities forgotten on a duplicate, zero keeps the set.
    int              rank_offset = 0; // Added to the stack count when selecting a rank.
    Slot             blocked_by = INVALID_SLOT;
    void (*effect)(EffectContext &, const Step &) = nullptr;
    Slot range_origin = INVALID_SLOT; // Active placement from which to measure this step's range.
    bool place_at_caster = false; // Pre-pull deployment may use the caster instead of the enemy.
    bool same_target = false; // Match the target of the last application of condition.
    bool consume_rank = false; // Clear each recipient's captured stacks after the last scheduled strike.
};

struct Resource
{
    std::string_view name;
    int              initial, low, high;
    tick_t           regen_interval  = 0;
    int              regen           = 0;
    Slot             on_spend        = INVALID_SLOT;
    int              spent_per_point = 1;
    std::string_view spend_talent{};
    Slot             spent_hit   = INVALID_SLOT;
    tick_t           first_regen = 0;
    bool             mana        = false;
    std::string_view macro_alias{};
    Slot             capacity_aura = INVALID_SLOT;
    int              capacity_per_stack = 0;
};

struct Stats
{
    int    attack = 0, critical = 0, power = 0, damage = 0, pve = 0, ignore = 0, strain = 0, fragile = 0, overcome = 0;
    int    strain_rating = 0, shield_flat = 0;
    int    channel_override                = -1; // Effective integer channel captured on application or impact.
    int    uncapped_power                  = 0;
    int    final_damage                    = 0;
    int    overcome_flat                   = 0;
    int    attack_flat                     = 0;
    int    class_attack_flat               = 0;
    int    strain_flat                     = 0;
    int    target_shield_percent           = 0;
    int    target_index                    = 0;
    int    weapon_flat                     = 0;
    int    target_resist                   = 0;
    int    spunk_layers                    = 0; // Keep the local tier for replay with live primary-stat buffs.
    int    critical_rating_bonus          = 0; // Raw rating only, separate from critical chance in basis points.
    bool   operator==(const Stats &) const = default;
};

struct Modifier
{
    Slot             aura;
    int              stacks;
    Stats            stats;
    std::string_view choice{};
    Slot             resource = INVALID_SLOT;
    int              low = 0, high = 0;
    double           channel_scale = 1.;
    bool             replaced_by_raid = false;
    int              max_distance = 0;
    int              target_life_below = 0; // Exclusive threshold in basis points, zero disables the condition.
    bool             requires_root = false;
};

enum class AreaCenter { Caster, Target, Ground };

// Each damage component has its own footprint. A cast can mix single-target
// damage, a splash and an independent weapon or periodic component.
struct Area
{
    AreaCenter center = AreaCenter::Caster;
    int radius = 0, limit = 1;
    Slot field = INVALID_SLOT;
    Slot required = INVALID_SLOT;
    int layers = 0;
    int secondary_scale = 1024;
    int extra_damage = 0, primary_pve = 0;
    int shrink_interval = 0;
    bool repeat_triggers = false;
    std::string_view choice{}, extra_choice{}, primary_choice{};
    Slot bounce_exclusion = INVALID_SLOT;
    bool exclude_primary = false;
    Slot double_limit_aura = INVALID_SLOT;
    int secondary_channel = -1; // A separate attack coefficient, preserving the flat base.
    bool mark_on_cast = false; // Channel recipients can leave, but cannot join after the first cast.
    bool post_after_area = false; // Apply primary hit effects once all recipients have taken this pulse.
    int rear_radius = -1; // Optional asymmetric reach along the encounter axis.
    Slot field_condition = INVALID_SLOT; // Use field as the origin only while this stance is active.
};

// Resolve the component after selecting a victim, before rolling that hit.
struct RecipientHit
{
    Slot effect;
    Slot aura = INVALID_SLOT;
    int stacks = 0;
    int beyond = 0;
};

struct Hit
{
    int                   fixed = 0, spread = 0;
    int                   channel = 0;
    int                   weapon  = 0;
    int                   ticks = 0, interval = 0;
    bool                  physical = true;
    Stats                 passive{};
    std::vector<Modifier> modifiers;
    std::vector<int>      rank_channels;
    int                   inherited_attack_bp = 10000;
    std::vector<Step>     post_damage;
    bool                  fixed_equipment_damage = false;
    bool                  triggers_equipment     = true;
    std::vector<std::pair<int, int>> rank_base_spread;

    std::vector<Step> pre_damage;
    bool light_weapon = false;
    bool expected_critical = false; // 无质伤害按快照会心期望结算，不产生会心事件。

    Area area;
    std::vector<Step> secondary;
    int impact_range = 0; // Independent swings, pets and recurring attacks check on each hit.
    int critical_rating_divisor = 0; // Nonzero for direct conversion of snapshot rating to damage.
    std::vector<RecipientHit> recipient_hits;
    int Channel(int rank) const { return rank_channels.empty() ? channel : rank_channels.at(rank - 1); }
};

struct Aura
{
    bool              target         = false;
    Slot              damage         = INVALID_SLOT;
    bool              hasted         = false;
    bool              keep_next_tick = false;
    // Periodic non-damage actions, e.g. recover rage and lose one stack.
    std::vector<Step> pulse;
    std::string_view  extra_tick_talent{};
    int               extra_ticks = 1;
    int               first_tick = 0, interval_padding = 0;
    bool              stance_timing = false;
    int               max_remaining_ticks = 0;
    bool              separate_stack_hits = false;
    std::vector<Step> expire;
    int scheduled_pulses = 0; // On application: pulse now and queue this many subsequent pulses.
    bool unique_target = false; // Reapplying this DOT moves it to the new recipient.
    bool lock_target = false;   // Self timer that resolves its pulse or expiry on the original enemy.
    Slot placement_source = INVALID_SLOT; // Ground effect retains the original trap position.
    Slot pulse_origin = INVALID_SLOT;
    int pulse_range = 0;
    bool aimed_pulse = false; // Fire at placed_at, even if the original target moved.
    bool accelerating_field = false; // Each stack adds one pulse per base interval.
};

struct Action
{
    Slot              resource = INVALID_SLOT;
    int               cost     = 0;
    Slot              required = INVALID_SLOT, forbidden = INVALID_SLOT;
    std::string_view  choice{};
    std::vector<Step> impact;
    int               pulses = 1, spacing = 0;
    Slot              free_cd           = INVALID_SLOT;
    bool              hasted_cd         = false;
    tick_t            lock              = 0; // Minimum action lock independent of the shared GCD.
    tick_t            chain_window      = 0;
    int               channel_cost_step = 0, extra_pulses = 0, max_cost_steps = 0;
    Slot              finisher  = INVALID_SLOT;
    int               charges   = 1;
    Slot              gcd_group = 0;
    int               range     = 0;
    Slot              capture = INVALID_SLOT, instant = INVALID_SLOT;
    bool              cooldown_on_finish = false;
    std::vector<Step> pre_cast, post_cast;
    // Sample once at cast start, before spending sword dance or style.
    Slot              timing_resource   = INVALID_SLOT;
    int               empowered_spacing = 0;
    bool              pulses_per_point  = false;
    bool              fixed_cast_time   = false;
    Slot              also_forbidden    = INVALID_SLOT;
    int               execute_below     = -1;
    int               points_per_pulse  = 1;
    Slot              alternate_instant = INVALID_SLOT;
    Slot              free_cost         = INVALID_SLOT;
    tick_t            channel_duration  = 0;
    int               instant_at        = 0;
    Slot              channel_buff      = INVALID_SLOT;
    int               buff_pulses       = 0;
    bool              ground_gcd = false;
    Slot              clear_on_channel_end = INVALID_SLOT;
    Slot              refund_channel_point = INVALID_SLOT;
    bool              distribute_pulses = false; // Round the full channel once and distribute leftover frames.
    bool              later_remainder = false;
    Slot              check_gcd_group = INVALID_SLOT;
    bool              shared_repayment = false;
    int               minimum_mana_quarters = 0;
    Slot              cooldown_aura = INVALID_SLOT;
    tick_t            aura_cooldown = 0;
    Slot              alternate_gcd_aura = INVALID_SLOT, alternate_gcd_group = 0;
    tick_t            minimum_aura_time = 0;
    Slot              defer_swing = INVALID_SLOT;
    bool              precombat_cast = false;
    int               required_layers = 1;
    bool              stance_cast = false;
    bool              stance_cooldown = false;
    bool              cast_while_channeling = false;
    bool              release_charged = false;
    Slot              bypass_cooldown_aura = INVALID_SLOT, weapon_free_cost = INVALID_SLOT;
    bool              instant_during_bypass = false;
    Slot              range_aura = INVALID_SLOT;
    int               aura_range = 0;
    Slot              range_origin = INVALID_SLOT;
    std::array<Slot, 3> required_any{ INVALID_SLOT, INVALID_SLOT, INVALID_SLOT };
    Slot nearby_placement = INVALID_SLOT;
    int placement_reach = 0;
    Slot compatible_channel = INVALID_SLOT;
    Slot required_link = INVALID_SLOT;
    bool self_cast = false; // Does not require the selected enemy to be present.
    Slot instant_threshold_aura = INVALID_SLOT; // Gate only the resource-based instant cast.
    bool allows_during(Slot channel) const
    {
        return cast_while_channeling && (compatible_channel == INVALID_SLOT || compatible_channel == channel);
    }
    // Additional resolved skill/aura references for a compound school action.
    std::array<Slot, 3> effect_slots{ INVALID_SLOT, INVALID_SLOT, INVALID_SLOT };
};

// School-specific compound effects issue the same logged actions as built-in steps.
class EffectContext
{
protected:
    EffectContext(const State &s, const Action *a) : state(s), action(a) {}
public:
    const State &state;
    const Action *action;
    virtual int Stacks(Slot) const = 0;
    virtual int Resource(Slot) const = 0;
    virtual void ChangeResource(Slot, int delta) = 0;
    virtual void SetAura(Slot, int delta, tick_t duration = 0, int dot_bonus = 0) = 0;
    virtual void Hit(Slot, int rank = 1) = 0;
    virtual void HitWithBonus(Slot, int rank, int final_damage) = 0;
    virtual bool TryStartGcd(Slot group, tick_t frames) = 0;
    virtual void StartCooldown(Slot) = 0;
    virtual void ShortenCooldown(Slot, tick_t) = 0;
    virtual uint64_t Roll() = 0;
    virtual int PanelCritBasisPoints() const = 0;
    virtual void RecordDistinct(const Step &, int id) = 0;
};

struct CastVariant
{
    Slot             slot;
    std::string_view talent;
    SkillDescriptor  skill;
    Action           action;
    std::string_view other_talent{};
};

struct EnchantTier
{
    std::string_view name, slot;
    int              skill_id, base;
};

inline constexpr EnchantTier DamageEnchants[] = {
    { "昆吾·弦刃",      "伤腕", 37562, 13524 },
    { "昆吾·弦刃·英雄", "伤腕", 37562, 19745 },
    { "刃凌",           "伤鞋", 37561, 9017  },
    { "刃凌·英雄",      "伤鞋", 37561, 13164 }
};
inline constexpr std::string_view BeltEnchant = "伤腰·不稳定增伤", WindPendant = "风特效腰坠",
                                  WaterWeapon = "水特效武器·灭虚", ClassSet = "门派四件套";

struct LegendaryTier { std::string_view name; int strain_per_stack; };
inline constexpr LegendaryTier LegendaryWeapons[]{
    {"橙武·960品", 57}, {"橙武·1030品", 64}, {"橙武·1110品", 72}, {"橙武·1170品", 77}, {"橙武·1240品", 84},
    {"橙武·34000品（旧版）", 15} // 29608 第 17 档，保留当季团本中的旧武器。
};
inline constexpr std::string_view Legendary = "50级橙武"; // Internal choice shared by the weapon tiers.

// The event and its rank identify an effect. Several items share a proc,
// while identically named items may carry different ranks. Existing scenario
// names remain valid so historical runs and the C API keep their meaning.
struct GearOption
{
    std::string_view name, slot, event;
    std::string_view alternate{};
};

inline constexpr GearOption InstanceEquipment[]{
    {"残阳深", "腰带", "gain_40790_5", "gain_40790_6"},
    {"见天心", "腰带", "gain_40791_4"},
    {"晚山青", "护腕", "gain_40788_5", "gain_40788_6"},
    {"陌微尘", "戒指", "gain_41065_4"},
    {"疏雨落", "戒指", "gain_40802_4", "gain_40802_5"},
    {"落潮平", "戒指", "gain_40803_5"},
    {"无观冠·适应之力", "帽子", "gain_38934_10"},
    {"无观囊·加速攻击", "暗器", "gain_46727_2"},
    {"无观项链·破防转攻击", "项链", "gain_38946_14"},
    {"无观项链·会心转无双", "项链", "gain_38945_10"},
    {"动寒星", "护腕", "gain_42767_3"}, {"满庭月", "护腕", "gain_42767_3"},
    {"影凋零", "腰带", "gain_42767_3"}, {"月照庭", "腰带", "gain_42767_3"},
    {"无观囊·伤害13档", "暗器", "gain_38950_13"}, {"无观囊·伤害14档", "暗器", "gain_38950_14"},
    {"无观鞋·会心", "鞋子", "gain_38939_10"}, {"无观鞋·破防", "鞋子", "gain_38944_10"},
    {"腰带·双属性188", "腰带", "gain_40790_4"},
    {"护腕·巽4档", "护腕", "gain_40788_4"}, {"护腕·巽7档", "护腕", "gain_40788_7"},
    {"戒指·破防425", "戒指", "gain_40802_6"}, {"戒指·会心268", "戒指", "gain_40803_4"},
    {"戒指·会心425", "戒指", "gain_40803_6"},
    {"无观囊·伤害9档", "暗器", "gain_38950_9"}, {"无观囊·伤害10档", "暗器", "gain_38950_10"},
    {"无观囊·加速攻击181", "暗器", "gain_46727_1"},
    {"无观项链·破防转攻击64", "项链", "gain_38946_11"},
    {"无观项链·破防转攻击256", "项链", "gain_38946_9", "gain_38946_10"},
    {"无观项链·破防转攻击268", "项链", "gain_38946_12", "gain_38946_13"},
    {"无观项链·会心转无双448", "项链", "gain_38945_9"}
};

inline constexpr std::string_view ItemEffect(std::string_view name, std::string_view event)
{
    if (event.empty()) return {};
    if (event == "gain_4877_87") return WaterWeapon;
    for (const auto &option : InstanceEquipment) {
        if (option.event != event && option.alternate != event) continue;
        // The speed DoT is shared by four items across two slots.
        if (event != "gain_42767_3" || option.name == name) return option.name;
    }
    return {};
}

struct Prepared;

struct TimingAdjustment
{
    std::string_view choice;
    Slot skill;
    int cooldown, cast_time;
};

struct SchoolInfo
{
    std::string_view code, faction, major, damage;
    int attack_from_major = 0, crit_from_major = 0, overcome_from_major = 0;
};

struct RaidDefaults
{
    std::string_view formation, family;
    bool penetration_perfume = false;
    std::string_view whetstone = "苍生·坠宵淬晶（攻击）", dish = "创意料理（-气血+攻击）";
    int gear_score = 17188, hanxiao_stacks = 100;
    bool provides_attack_buff = false;
    std::string_view own_formation;
};

struct SavedDefaults
{
    std::string_view macro_digest;
    std::vector<std::string_view> talents_v6, talents_v7;
    std::vector<std::string_view> added_recipes_v7, removed_recipes_v7, added_recipes_v8;
    bool all_recipes_added_v7 = false;
};

struct Book
{
    SavedDefaults saved;
    SchoolInfo info;
    RaidDefaults raid;
    int display_order = std::numeric_limits<int>::max();
    bool precombat = false, initial_qidian_option = false;
    std::string_view alias, weapon_effect;
    std::vector<std::pair<std::string_view, std::string_view>> recipe_aliases;
    std::string_view              code, name, default_macro;
    Attributes                    default_attributes;
    int                           default_major = 0;
    std::vector<std::string_view> default_recipes, default_talents, default_equipment;
    std::array<Slot, 4>           enchant_hits{};
    Slot                          belt_low = INVALID_SLOT, belt_high = INVALID_SLOT, water = INVALID_SLOT;
    Slot                          legendary_strain = INVALID_SLOT;
    Slot                          manual_attack = INVALID_SLOT; // Explicit macro casts replace this attack's automatic trigger.
    std::vector<Resource>         resources;
    std::vector<SkillDescriptor>  skills; // Casts and damage identities share a name registry.
    std::vector<BuffDescriptor>   buffs;
    std::vector<Action>           actions;
    std::vector<CastVariant>      variants;
    std::vector<Hit>              hits;
    std::vector<Aura>             auras;
    std::vector<Slot>             castable;
    std::vector<NameBinding>      items;
    std::vector<std::string_view> skill_aliases, buff_aliases;
    std::vector<std::string_view> talents, recipes, equipment, preset_only_recipes;
    std::vector<std::pair<std::string_view, std::string_view>> recipe_groups;
    std::vector<TimingAdjustment>                                  timing_adjustments;
    std::map<std::string_view, std::string_view>                single_target_recipe_notes;
    std::vector<Slot>                                          initial_auras;
    Slot                                                       tether = INVALID_SLOT;
    int                                                        tether_range = 0;
    Slot                                                       pursuit_hit = INVALID_SLOT;
    Slot                                                       pursuit_bonus = INVALID_SLOT;
    int                                                        pursuit_limit = 0;
    Slot                                                       haste_stance = INVALID_SLOT;
    Slot                                                       enhanced_haste_stance = INVALID_SLOT;
    int                                                        enhanced_haste = 0;
    int                                                        stance_haste = 0;
    void (*adjust)(Prepared &) = nullptr;

    bool LegendaryChoice(std::string_view choice) const
    {
        return choice == Legendary || (!weapon_effect.empty() && choice == weapon_effect);
    }

    std::string_view ItemForEquipment(std::string_view gear) const
    {
        const bool tier = std::ranges::find(LegendaryWeapons, gear, &LegendaryTier::name) != std::end(LegendaryWeapons);
        for (const auto &item : items) {
            const auto choice = actions[item.slot].choice;
            if (choice == gear || (tier && LegendaryChoice(choice))) return item.name;
        }
        return {};
    }

    SkillCatalog Catalog() const
    {
        SkillCatalog result{ skills, buffs, castable, skill_aliases, buff_aliases };
        result.items = items;
        for (std::size_t i = 0; i < resources.size(); ++i) {
            result.resources.at(i) = { resources[i].name, resources[i].low < 0, resources[i].macro_alias };
        }
        return result;
    }
};

inline std::string_view EquipmentSlot(const Book &book, std::string_view name)
{
    for (const auto &option : InstanceEquipment) if (option.name == name) return option.slot;
    for (const auto &enchant : DamageEnchants) {
        if (enchant.name == name) {
            return enchant.slot;
        }
    }
    if (name == WaterWeapon || (!book.weapon_effect.empty() && name == book.weapon_effect) || std::ranges::find(LegendaryWeapons, name, &LegendaryTier::name) != std::end(LegendaryWeapons))
    {
        return "武器";
    }
    return {};
}

std::span<const Book> Books();
const Book           *Find(std::string_view code);

void ValidateEncounter(const Encounter &encounter);

// Applies only to the button's target check, never a pulse, impact or area radius.
struct CastReach
{
    int yards = 0;
    int percent = 0;

    static CastReach FromFormation(std::string_view name)
    {
        if (name == "蓬莱阵") return {1, 0};
        if (name == "段氏阵" || name == "段氏阵（常驻）") return {0, 103};
        return {};
    }

    double apply(int range) const { return range * (1024 + percent) / 1024. + yards; }
    bool active() const { return yards || percent; }
};

struct Prepared
{
    CastReach cast_reach;
    int effective_major = 0, major_with_sleeve = 0;

    void extendRange(std::string_view talent, int yards, std::initializer_list<std::string_view> names)
    {
        if (!std::ranges::contains(config.talents, talent)) return;
        for (auto name : names) {
            const auto it = std::ranges::find(skills, name, &SkillDescriptor::name);
            ranges.at(it - skills.begin()) += yards;
        }
    }
    std::vector<TeamWindow> team_windows;
    Slot raid_pollen = INVALID_SLOT, raid_mist = INVALID_SLOT, mist_alias = INVALID_SLOT;
    int raid_pollen_damage = 0, raid_hanxiao_stacks = 100;
    Config                             config;
    std::vector<const Action *>        actions;
    std::vector<SkillDescriptor>       skills;
    std::vector<Resource>              resources;
    std::vector<Step>                  opening;
    // Pre-pull placements whose first periodic tick is still pending at frame zero.
    std::vector<std::pair<Slot, tick_t>> opening_auras_elapsed, opening_cooldowns;
    tick_t                             opening_gcd = 0;
    Slot                               distant_target_aura = INVALID_SLOT;
    double                             distant_threshold = 0.;
    tick_t                             distant_linger = 0;
    std::vector<bool>                  enabled_actions;
    std::vector<std::vector<Step>>     impacts, pre_cast, post_cast, pulses, pre_damage, post_damage, expires;
    std::vector<Area> areas;
    std::vector<std::vector<Step>> secondary;
    std::vector<std::vector<Modifier>> modifiers;
    std::vector<Stats>                 passive;
    std::vector<Slot>                  dot_effects;
    std::vector<int>                   dot_ticks, aura_stack_caps, base_intervals;
    std::vector<int>                   gcd_reduction, mana_cost_quarters, ranges, cooldown_reduction;
    int                                crit_basis_points;
    double                             haste;
    int                                stance_haste = 0;
    bool                               has_gear_or_raid_effects = false;
    int                                legendary_strain_per_stack = 0;
    Slot bracer_hit = INVALID_SLOT, ring_crit = INVALID_SLOT, ring_overcome = INVALID_SLOT;
    int ring_crit_amount = 0, ring_overcome_amount = 0, attack_trinket_amount = 0;
    Slot adaptive_crit = INVALID_SLOT, adaptive_overcome = INVALID_SLOT, attack_trinket = INVALID_SLOT;
    tick_t attack_trinket_duration = 0;
    Slot speed_dot = INVALID_SLOT, trinket_hit = INVALID_SLOT;
    Slot shoe_crit = INVALID_SLOT, shoe_overcome = INVALID_SLOT;
    Slot wrist_proc = INVALID_SLOT, shoe_proc = INVALID_SLOT, belt_low = INVALID_SLOT, belt_high = INVALID_SLOT, water = INVALID_SLOT;
};

using Preparation = std::shared_ptr<const Prepared>;
Preparation Prepare(const Config &, bool liveTeam = false, int formationMajorBonus = 0);
} // namespace JX3DPS::runtime::season50
