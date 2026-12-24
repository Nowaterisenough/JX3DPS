#pragma once
#include <nlohmann/json.hpp>

#include "src/class/common/builder.hpp"

namespace JX3DPS::runtime::season50 {
using Choices = nlohmann::json;

inline Step custom(void (*callback)(EffectContext &, const Step &), int amount = 0, Slot key = 0, Slot extra = INVALID_SLOT)
{
    return { .op = Op::School, .slot = key, .amount = amount, .extra = extra, .effect = callback };
}

// Do not grant party effects here. The receiver must still pass target, range,
// shared lockout and stacking checks after a real aura changes.
inline Book support(std::string_view code, std::string_view name, std::string_view sect, const Choices &options,
                    bool trackTankHits = false)
{
    Builder b(code, name, "");
    auto   &school                        = b.definition();
    school.info                           = { code, sect, "根骨", "Neutral" };
    school.default_attributes.attack_base = 0;
    auto value                            = [&](const char *k) {
        return options.value(k, 0);
    };
    auto on = [&](const char *k) {
        return value(k) != 0;
    };
    // A missing passive suppresses the aura itself, not the underlying spell.
    auto passive = [&](const char *field, Step step) {
        if (!std::ranges::contains(school.talents, std::string_view(field))) {
            school.talents.push_back(field);
        }
        return b.selected(field, step);
    };
    auto self = [&](std::string_view key, int ticks, int layers = 1) {
        b.state({ 0, key, ticks, 0, layers }, false);
    };
    auto enemy = [&](std::string_view key, int ticks) {
        b.state({ 0, key, ticks, 0, 1 }, true);
    };
    // Start one melee swing timer on the first completed attack. All four weapon
    // attacks are physical, even when the triggering tank skill is magical.
    auto attacks = [&](bool physical, int id, std::string_view swing, int interval,
                       std::initializer_list<std::string_view> names) {
        if (!trackTankHits) return;
        constexpr auto timer = "普攻计时";
        b.state({ 0, timer, 0, interval, 1 }, false, true, true);
        const int offset = value("swingCrit") - value("tankCrit") * 100;
        b.damage(id, swing, { .physical = true, .passive = { .critical = offset }, .triggers_equipment = false });
        b.impact_range(4, { swing });
        b.pulse(timer, { b.hit(swing) });
        for (auto skill : names) {
            b.damage(0, skill, { .physical = physical,
                                 .post_damage = { b.when(timer, b.hit(swing), true), b.when(timer, b.apply(timer), true) },
                                 .triggers_equipment = false });
            if (skill == "盾飞") {
                b.on_expiry("盾飞在途", { b.apply("虚弱"), b.hit(skill) });
            } else {
                b.base_action(skill).impact.push_back(b.hit(skill));
            }
        }
    };
    if (code == "tl") {
        b.resource({ "战意", value("spirit"), 0, 5 });
        self("骑御", 0);
        self("驰骋", 80);
        self("号令三军", 960);
        self("撼如雷", 28800);
        enemy("破甲", 160);
        enemy("劲风", 224);
        enemy("破风", 224);
        if (on("riding")) {
            b.initial("骑御");
        }
        if (on("pozhen")) {
            // 31884 的每一跳只增加持续时间。主动打断保留已唱完的部分。
            self("破阵势", 48);
            b.cast("破阵乐", 28800, 24, 0,
                   {.forbidden = b.buff("骑御"), .pulses = 20, .spacing = 16, .fixed_cast_time = true},
                   {{.op = Op::ExtendAura, .slot = b.buff("破阵势"), .duration = 48}});
            b.alias("破阵乐", "号令三军");
        } else {
            b.cast("号令三军", 28800, 24, 48, { .forbidden = b.buff("骑御"), .cooldown_on_finish = true }, { b.apply("号令三军") });
        }
        b.cast("任驰骋", 640, 24, 12, { .forbidden = b.buff("骑御"), .charges = 2 }, { b.apply("骑御"), b.apply("驰骋") });
        b.cast("下马", 1, 0, 0, { .required = b.buff("骑御") }, { b.remove("骑御") });
        b.cast("乘龙箭", 480, 24, 8, { .required = b.buff("骑御"), .range = 25, .cooldown_on_finish = true }, { b.apply("破甲"), b.gain(0, 1) });
        b.cast("龙吟", 128 - 16 * value("yinBook") - (on("liuhou") ? 64 : 0), 24, 0, { .range = 8 }, { b.apply(on("wind") ? "劲风" : "破风"), b.gain(0, 2) });
        b.cast("穿云", 32 - 8 * value("chuanBook"), 24, 0, { .range = 4 }, { b.gain(0, 1) });
        b.cast("龙牙", 0, 24, 0, { .resource = 0, .cost = 3, .range = 4 }, { b.gain(0, -3) });
        b.cast("撼如雷", 480, 0, 0, {}, { b.apply("撼如雷") });
        attacks(true, 12, "梅花枪法", 25, { "乘龙箭", "龙吟", "穿云", "龙牙" });
        if (trackTankHits) b.defer_swing("任驰骋", "普攻计时");
    } else if (code == "mz") {
        b.resource({ "日灵", value("sun"), 0, 100 });
        b.resource({ "月魂", value("moon"), 0, 100 });
        self("圣浴明心", 128);
        self("朝圣", 128);
        enemy("戒火", 240);
        const auto mode  = value("prayer");
        const auto bless = mode == 1 ? "圣浴明心" : "朝圣";
        // Fixed channel, independent of haste. The team aura ends when the
        // channel ends, including on /fcast interruption.
        b.cast("朝圣言", value("prayerCD") * 16, 16, 0, { .pulses = 8, .spacing = 16, .fixed_cast_time = true }, {});
        if (mode != 2) {
            b.pre_cast("朝圣言", { b.apply(bless) });
            b.base_action("朝圣言").clear_on_channel_end = b.buff(bless);
        }
        if (mode == 3) {
            for (int r : { 0, 1 }) {
                for (int n = 2; n <= 100; n += 2) {
                    b.pre_cast("朝圣言", { b.at(r, n, n + 1, b.shorten("朝圣言", n / 2 * 16)) });
                }
            }
            b.pre_cast("朝圣言", { b.gain(0, -100), b.gain(1, -100) });
        }
        std::vector<Step> fire;
        if (!on("flame")) {
            fire.push_back(b.apply("戒火"));
        }
        if (on("cut")) {
            fire.push_back(b.gain(0, 40));
        }
        b.cast("戒火斩", on("fireBook") ? 80 : 96, 16, 0, { .range = 20 }, fire);
        b.cast("烈日斩", 96, 16, 0, { .range = 4 }, { b.gain(0, 40) });
        b.cast("银月斩", 96, 16, 0, { .range = 8 }, { b.gain(1, 40) });
        b.cast("赤日轮", 0, 16, 0, { .range = 4 }, { b.gain(0, 20) });
        b.cast("幽月轮", 0, 16, 0, { .range = 4 }, { b.gain(1, 20) });
        b.cast("净世破魔击·日", 0, 16, 0, { .resource = 0, .cost = 100, .range = 4 }, { b.gain(0, -100) });
        b.cast("净世破魔击·月", 0, 16, 0, { .resource = 1, .cost = 100, .range = 4 }, { b.gain(1, -100) });
        attacks(false, 4326, "大漠刀法", 15, { "戒火斩", "烈日斩", "银月斩", "赤日轮", "幽月轮", "净世破魔击·日", "净世破魔击·月" });
        if (on("refund")) {
            for (auto n : { "戒火斩", "烈日斩", "银月斩", "赤日轮", "幽月轮", "净世破魔击·日" }) {
                b.post_cast(n, { b.shorten("朝圣言", 16) });
            }
            b.post_cast("净世破魔击·月", { b.shorten("朝圣言", 48) });
        }
    } else if (code == "tg") {
        const int cap = on("fort") ? 200 : 100;
        b.resource({ .name = "怒气", .initial = value("anger"), .low = 0, .high = 100, .macro_alias = "rage" });
        if (value("block") > cap) {
            throw std::invalid_argument("铁骨衣初始格挡值超过上限");
        }
        b.resource({ "格挡值", value("block"), 0, cap });
        b.resource({ "肃驾余量", 0, 0, 10 });
        self("振奋", 480);
        self("寒啸千军", 240);
        self("擎刀", 240);
        self("盾墙", 640);
        self("盾飞在途", 2);
        self("换刀", 6);
        enemy("虚弱", 400);
        b.cast("寒啸千军", 480, 24, 0, { .resource = 1, .cost = 20, .gcd_group = 2 }, { b.gain(1, -20), b.apply("寒啸千军") });
        auto shield  = b.buff("擎刀");
        auto spender = [&](int minimum, int extra) {
            return custom(
                [](EffectContext &f, const Step &step) {
                    int spend = step.amount + std::min(int(step.slot), (f.Resource(0) - step.amount) / 10 * 10);
                    f.ChangeResource(0, -spend);
                    if (step.extra) {
                        int bank = f.Resource(2) + spend;
                        f.ChangeResource(1, bank / 11);
                        f.ChangeResource(2, bank % 11 - f.Resource(2));
                    }
                },
                minimum,
                extra,
                Slot(on("sujia")));
        };
        b.cast("盾挡",
               0,
               24,
               0,
               { .resource = 0, .cost = 10, .forbidden = shield, .gcd_group = 2, .check_gcd_group = 3 },
               { passive("zhen", b.apply("振奋")) });
        if (on("guardCost")) {
            b.pre_cast("盾挡", { spender(10, 90) });
        }
        b.cast("盾壁", 960, 24, 0, {}, { b.gain(1, on("suijiu") ? cap * 3 / 10 : 0) });
        b.cast("盾墙", on("sulie") ? 960 : 560, 16, 0, { .resource = 1, .cost = 21, .forbidden = shield },
               { b.gain(1, on("sulie") ? -5 : -15), b.apply("盾墙") });
        b.cast("收盾墙", 1, 0, 0, { .required = b.buff("盾墙") }, { b.remove("盾墙") });
        school.buffs[b.buff("盾墙")].interval = 16;
        b.pulse("盾墙", { b.gain(1, -2), b.at(1, 0, 0, b.remove("盾墙")) });
        b.cast("盾飞",
               on("jingting") ? 128 : 288,
               16,
               0,
               { .forbidden = shield, .charges = 3, .gcd_group = 1, .range = 20, .also_forbidden = b.buff("盾墙") },
               { b.apply("盾飞在途"), b.apply("换刀") });
        b.on_expiry("盾飞在途", { b.apply("虚弱") });
        b.on_expiry("换刀", { b.apply("擎刀") });
        school.buffs[shield].interval = 16;
        b.pulse("擎刀", { b.apply("虚弱") });
        b.cast("盾回", 0, 16, 2, { .required = shield, .gcd_group = 1, .fixed_cast_time = true }, { b.remove("擎刀") });
        self("盾刀连段", 48, 2);
        auto shortGuard = custom(
            [](EffectContext &f, const Step &s) {
                const int chain = f.Stacks(s.slot);
                if (!chain) {
                    f.TryStartGcd(3, 8);
                }
                f.SetAura(s.slot, chain == 2 ? -2 : 1);
            },
            0,
            b.buff("盾刀连段"));
        b.cast("盾刀", 0, 16, 0, { .forbidden = shield, .range = 4 }, { b.gain(0, 10), shortGuard });
        b.cast("盾压", 192 - 16 * value("slamBooks"), 24, 0, { .forbidden = shield, .range = 4 }, { b.gain(0, 20) });
        const auto wall = on("fuzhen") ? INVALID_SLOT : b.buff("盾墙");
        b.cast("盾猛", 240, 24, 0, { .forbidden = shield, .range = 12, .also_forbidden = wall },
               { b.gain(0, 15), b.remove("盾墙") });
        b.cast("盾击", 64, 16, 0, { .forbidden = shield, .charges = 3, .range = 4, .also_forbidden = wall },
               { b.gain(0, 10), b.shorten("盾飞", 32) });
        b.post_cast("盾击", { custom([](EffectContext &f, const Step &) { f.TryStartGcd(3, 8); }) });
        for (auto n : { "盾挡", "寒啸千军" }) {
            b.post_cast(n,
                        {
                            { Op::ResetGcd, 0 },
                            custom([](EffectContext &f, const Step &) { f.TryStartGcd(0, 24);              }
                            )
            });
        }
        for (auto n : { "盾压", "盾猛", "盾壁" }) {
            b.post_cast(n, { custom([](EffectContext &f, const Step &) { f.TryStartGcd(2, 24); }) });
        }
        for (auto n : { "盾刀", "盾猛", "盾击" }) {
            b.post_cast(n,
                        {
                            { .op = Op::RollResetCd, .slot = b.effect("盾压"), .amount = 3500 }
            });
        }
        int low = on("executeBook") ? 10 : 25;
        b.cast("绝刀", 160, 24, 0, { .resource = 0, .cost = low, .required = shield, .range = 6 }, { spender(low, 40) });
        b.cast("斩刀", 160, 24, 0, { .resource = 0, .cost = 15, .required = shield, .range = 12 }, { spender(15, 0) });
        attacks(true, 13039, "卷雪刀", 22, { "盾飞", "盾刀", "盾压", "盾猛", "盾击", "绝刀", "斩刀" });
        for (auto n : { "斩刀", "绝刀" }) {
            b.post_cast(n, { custom([](EffectContext &f, const Step &) { f.TryStartGcd(2, 24); }) });
        }
    } else if (code == "xs") {
        b.resource({ "禅那", value("zen"), 0, 3 });
        self("禅语", 400);
        b.state({ 9801, "拿云", 0, 0, 3 }, false);
        self("普渡四方", 0);
        enemy("立地成佛", 320);
        auto refund  = b.gain(0, on("roarBack") ? 1 : 0);
        refund.range = 8;
        b.cast("大狮子吼",
               ((on("shixiao") ? 50 : 38) - value("roarBook")) * 16,
               24,
               0,
               { .resource = 0, .cost = 1 },
               { b.gain(0, -3), refund, passive("chan", b.apply("禅语")) });
        b.cast("普渡四方", 32 - 4 * value("puBook"), 24, 0, { .range = 4 }, { b.apply("普渡四方"), b.gain(0, on("nie") ? 1 : 0) });
        b.cast("韦陀献杵",
               0,
               24,
               0,
               { .resource = 0, .cost = 1, .range = 4 },
               { b.when("普渡四方", passive("li", b.apply("立地成佛"))), b.remove("普渡四方"), b.gain(0, -3), b.gain(0, on("weiBack") ? 1 : 0) });
        b.cast("拿云式",
               0,
               24,
               0,
               { .resource = 0, .cost = 1, .required = b.buff("拿云"), .range = 4, .execute_below = 3000 },
               { b.life(2999, 10000, b.remove("拿云")), b.when("普渡四方", passive("li", b.apply("立地成佛"))), b.remove("普渡四方"), b.gain(0, -3), b.gain(0, 1) });
        attacks(false, 11, "六合棍", 25, { "普渡四方", "韦陀献杵", "拿云式" });
    } else if (code == "bt") {
        self("仙王蛊鼎", 480);
        b.cast("仙王蛊鼎", value("dingCD") * 16, 24, value("dingCast") * 4, { .cooldown_on_finish = true }, { b.apply("仙王蛊鼎") });
        b.cast("鼎佑苍生", 0, 24, 0, { .required = b.buff("仙王蛊鼎") }, { b.remove("仙王蛊鼎") });
        b.cast("醉舞九天", 0, 24, 0, { .pulses = 6, .spacing = 12 }, {});
        b.cast("冰蚕牵丝", 0, 24, 28 - 4 * value("silkBooks"), {}, {});
    } else if (code == "ys") {
        b.resource({ "剑舞点", value("dance"), 0, 5 });
        self("剑舞", 0);
        self("剑舞加速", 0);
        self("左旋右转", 1920);
        self("袖气", 28800);
        b.cast("名动四方", 0, 24, 0, { .forbidden = b.buff("剑舞") }, { b.apply("剑舞"), b.at(0, 1, 5, b.apply("剑舞加速")) });
        b.cast("婆罗门", on("zanxing") ? 880 : 0, 24, 0, {}, { b.apply("袖气") });
        b.cast("上元点鬟", 0, 24, 0, { .required = b.buff("剑舞") }, {});
        if (on("zanxing")) b.post_cast("上元点鬟", { b.shorten("婆罗门", 16) });
        b.cast("王母挥袂", 192, 24, 0, { .required = b.buff("剑舞") }, { b.gain(0, 1), b.apply("剑舞加速") });
        b.cast("回雪飘摇",
               0,
               24,
               0,
               { .required = b.buff("剑舞"), .pulses = 3, .spacing = 12, .timing_resource = 0, .empowered_spacing = 7, .channel_buff = b.buff("剑舞加速") },
               {});
        b.pre_cast("回雪飘摇", { b.gain(0, -1), b.at(0, 0, 0, b.remove("剑舞加速")) });
        b.cast("左旋右转",
               value("danceCD") * 16,
               24,
               0,
               { .required = b.buff("剑舞"), .pulses = 5, .spacing = 15 },
               { custom(
                   [](EffectContext &f, const Step &s) {
                       int remaining = std::max(0, f.state.self_buff_expires_at[s.slot] - f.state.now);
                       f.SetAura(s.slot, 1, std::min(1920, remaining + 384));
                   },
                   0,
                   b.buff("左旋右转")) });
    } else if (code == "lj") {
        const bool spread = on("flow");
        b.resource({ "墨意", value("ink"), 0, 60 });
        self("白子", 0, 5);
        self("黑子", 0, 5);
        self("秋肃", 960);
        self("皎素", 160);
        b.cast("彼针",
               ((spread ? 60 : 8) - value("needleBooks")) * 16,
               24,
               on("inkBook") ? 16 : 24,
               { .cooldown_on_finish = true },
               { b.gain(0, on("inkBook") ? 40 : 0), passive("qiu", b.apply("秋肃")) });
        b.cast("握针", 0, 24, 0, {}, { passive("qiu", b.apply("秋肃")) });
        auto add = [&](std::string_view n, std::string_view opposite) {
            std::vector<Step> v{ passive("qiu", b.apply("秋肃")) };
            if (spread) {
                for (int count = 1; count <= 5; count++) {
                    auto refund         = b.when(opposite, b.shorten("彼针", 40 * count));
                    refund.exact_stacks = count;
                    v.push_back(refund);
                }
            }
            v.push_back(b.when(opposite, b.apply(n), true));
            v.push_back(b.remove(opposite, 5));
            return v;
        };
        auto black = add("黑子", "白子");
        black.push_back(b.gain(0, 10));
        b.cast("提针", 0, 24, 32 - 4 * value("shortBooks"), {}, black);
        b.cast("长针", 0, 24, 56 - 4 * value("longBooks"), { .timing_resource = 0, .instant_at = 21 }, add("白子", "黑子"));
        b.pre_cast("长针", { b.at(0, 21, 100, b.gain(0, -20)) });
        std::vector<Step> pop{ b.when("白子", b.apply("皎素")), passive("qiu", b.apply("秋肃")) };
        if (spread) {
            for (int count = 3; count <= 5; count++) {
                for (auto c : { "黑子", "白子" }) {
                    auto refund         = b.when(c, b.shorten("彼针", 40 * count));
                    refund.exact_stacks = count;
                    pop.push_back(refund);
                }
            }
        }
        pop.push_back(b.remove("黑子", 5));
        pop.push_back(b.remove("白子", 5));
        b.cast("落子无悔", value("stoneCD") * 16, 24, 0, {}, pop);
    } else if (code == "xz") {
        self("商", on("fang") ? 432 : 288);
        self("角", on("fang") ? 432 : 288);
        self("庄周梦", 960);
        self("共鸣", on("fang") ? 432 : 288);
        b.cast("商", 0, 24, 0, {}, { b.apply("商"), passive("meng", b.apply("庄周梦")) });
        b.cast("角", 0, 24, 0, {}, { b.apply("角"), passive("meng", b.apply("庄周梦")) });
        b.cast("宫",
               0,
               24,
               on("fang") ? 0 : 28,
               {},
               { custom(
                     [](EffectContext &f, const Step &s) {
                         const bool spread = f.Stacks(s.slot) && f.Stacks(s.extra);
                         if (spread) {
                             f.SetAura(s.slot, 1);
                             f.SetAura(s.extra, 1);
                             f.SetAura(s.neutral_buff, 1);
                         }
                         // 只有扩散商角或引芳宫新挂持续治疗，才产生庄周梦。
                         if (spread || s.amount) f.SetAura(s.neutral_dot, 1);
                     },
                     on("fang"),
                     b.buff("商"),
                     b.buff("角")) });
        auto &impact           = b.base_action("宫").impact;
        impact[0].neutral_buff = b.buff("共鸣");
        impact[0].neutral_dot  = b.buff("庄周梦");
        impact[0].choice       = "meng";
    } else if (code == "ls") {
        b.resource({ "温寒", value("temp"), -5, 5 });
        b.resource({ .name = "内力", .initial = value("mana") * 10, .low = 0, .high = 1000, .mana = true });
        self("飘黄", 480);
        self("逐云隐匿", 128);
        self("千枝绽蕊", 0);
        self("千枝伏藏", 0);
        self("七情", 1680, 10);
        self("和合", 960);
        b.initial("千枝伏藏");
        school.buffs[b.buff("千枝绽蕊")].interval = 16;
        school.buffs[b.buff("千枝伏藏")].interval = 16;
        b.pulse("千枝绽蕊", { b.gain(1, -20), b.at(1, 0, 0, b.apply("千枝伏藏")), b.at(1, 0, 0, b.remove("千枝绽蕊")) });
        b.pulse("千枝伏藏", { b.gain(1, 10) });
        // One frame is the shortest command interval to prevent a zero-time
        // macro switching repeatedly in place. It is not a global cooldown.
        int switchCD = on("chang") ? 1 : 48;
        b.cast("千枝绽蕊", switchCD, 0, 0, { .resource = 1, .cost = 1, .required = b.buff("千枝伏藏") }, { b.remove("千枝伏藏"), b.apply("千枝绽蕊") });
        b.cast("千枝伏藏", switchCD, 0, 0, { .required = b.buff("千枝绽蕊") }, { b.remove("千枝绽蕊"), b.apply("千枝伏藏") });
        auto herb = [&](int delta) {
            return custom(
                [](EffectContext &f, const Step &s) {
                    const auto old      = f.Resource(0);
                    const int  diff     = s.amount ? s.amount : -old;
                    const int  reaction = diff * old < 0 ? std::min(std::abs(diff), std::abs(old)) : 0;
                    f.ChangeResource(0, diff);
                    if (s.extra && reaction) {
                        f.ChangeResource(1, reaction);
                    }
                },
                delta,
                0,
                Slot(on("chang")));
        };
        b.cast("逐云寒蕊",
               (value("flowerCD") - (on("piao") ? 24 : 0) - 2 * value("flowerBooks")) * 16,
               24,
               0,
               {},
               { b.apply(on("piao") ? "飘黄" : "逐云隐匿") });
        b.cast("白芷含芳", 0, 24, 24, {}, { herb(1) });
        b.cast("龙葵自苦", 368, 24, 0, {}, { herb(-2) });
        b.cast("七情和合", 368 - 16 * value("harmonyBooks"), 24, 0, {}, { b.gain(1, 30), herb(0), b.when("和合", b.apply("七情")), b.apply("和合") });
    } else {
        throw std::invalid_argument("未支持的心法");
    }
    return b.finish();
}
} // namespace JX3DPS::runtime::season50
