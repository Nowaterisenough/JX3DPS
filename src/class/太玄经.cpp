#include "common/builder.hpp"

namespace JX3DPS::runtime::season50 {
Book 太玄经()
{
    Builder b("txj", "太玄经", R"(# 魔盒宏适配 https://www.jx3box.com/macro/68824
/use 风·灭虚
/use 葛天八阕
/cast [buff:灯魂<3] 奇门飞宫
/cast [skill_notin_cd:起水卦&nobuff:世降共鸣] 起水卦
/cast [buff:水坎&buff:可施展祝由] 变卦
/cast [buff:火离&buff:世降共鸣] 变卦
/cast 祝由·火离
/cast [buff:世降共鸣&星运>=10] 御前星
/cast [nobuff:可施展祝由&星运>=200] 御前星
/cast [tnobuff:连极阵] 连极阵
/cast 镇星入舆
/cast 往者定
/cast 纵横三才
/cast [buff:葛天八阕] 天斗旋
/cast 兵主逆
/cast 天斗旋
/cast 三星临
)");
    auto &school = b.definition();
    school.info = { school.code, "衍天", "元气", "Neutral", 645, 123, 0 };
    school.display_order = 12;
    school.saved.macro_digest = "4f591684563c573ad224fd139326b62bddbff618c680016aab9da7967f7fa445";
    school.saved.talents_v7 = { "鬼遁", "御前星", "世降", "焚如", "连极阵", "知微", "顺祝", "亘天" };
    school.saved.talents_v6 = { "连极阵", "知微", "顺祝", "亘天" };
    school.precombat = true;
    school.weapon_effect = "神兵附伤";
    school.raid.formation = "易筋阵（常驻）";
    school.raid.penetration_perfume = true;
    // 旧配置把返闭惊魂的减调息写成 16／32 帧。读取时映射到当前两本秘籍，实际减 3／4 秒。
    school.recipe_aliases = {{"返闭惊魂·调息减16帧", "返闭惊魂·调息减3秒"}, {"返闭惊魂·调息减32帧", "返闭惊魂·调息减4秒"}};
    b.preset(2300,
             { 6657, 1448, 113, 1759, 208, 1290, 4212, 0, 1092 },
             { "三星临·5%伤害", "三星临·4%伤害", "三星临·4%会心", "三星临·3%伤害",
               "兵主逆·5%伤害", "兵主逆·4%伤害", "兵主逆·4%会心", "兵主逆·3%伤害",
               "天斗旋·5%伤害", "天斗旋·4%伤害", "天斗旋·4%会心", "天斗旋·调息减16帧",
               "鬼星开穴·5%伤害", "鬼星开穴·4%伤害", "鬼星开穴·4%会心", "鬼星开穴·3%会心",
               "返闭惊魂·调息减3秒", "返闭惊魂·调息减4秒", "返闭惊魂·延长灯魂",
               "奇门飞宫·调息减32帧", "奇门飞宫·调息减16帧",
               "起卦·调息减32帧", "起卦·调息减48帧",
               "变卦·顺序变卦" });
    b.choices({ "踏斗", "列宿游", "鬼遁", "御前星", "世降", "焚如", "连极阵", "知微", "顺祝", "亘天", "灵器", "镇星入舆", "荧入白" }, {}, { "神兵附伤" });
    b.default_talents({ "亘天", "灵器", "御前星", "顺祝", "鬼遁", "镇星入舆", "荧入白", "焚如", "世降" });
    b.resource({ "星运", 100, 0, 100 });
    b.state({ 32130, "水卦加速", 48, 0, 1 }, false);
    b.stance_haste("水卦加速", 52);
    b.state({ 32130, "鬼遁加速", 48, 0, 1 }, false);
    school.enhanced_haste_stance = b.buff("鬼遁加速");
    school.enhanced_haste = 103;
    // 24378：三盏灯分别计时。仅三灯俱在时视为连局，默认同一高度。
    b.state({ 0, "灯魂", 0, 0, 3, true }, false);
    b.state({ 0, "连局", 0, 0, 1 }, false);
    b.state({ 0, "鬼遁水坎", 0, 0, 1 }, false);
    b.state({ 34429, "免费变卦", 120, 0, 2 }, false);
    for (auto n : {"灯位一", "灯位二", "灯位三"}) {
        b.state({ 0, n, 1440, 0, 1 }, false);
        b.on_expiry(n, { b.remove("灯魂"), b.remove("连局"), b.remove("免费变卦", 2) });
    }
    b.state({ 0, "山艮", 320, 0, 1 }, false);
    b.state({ 0, "知微", 480, 32, 2 }, true, true, true);
    b.state({ 0, "连极阵", 160, 32, 1 }, true, false, false);
    b.state({ 0, "明灯", 192, 0, 1 }, false, false, false);
    b.damage(0, "知微(DOT)", { 1, 0, 1400, 0, 15, 32, false, { .pve = 154 }, {} });
    b.damage(28815, "纵横三才", { 9, 3, 506, 0, 0, 0, false, { .pve = 154 }, {} });
    b.damage(42423, "纵横三才·主动", { 3, 9, 920, 0, 0, 0, false, { .pve = 154 }, {} });
    b.damage(33236, "列宿游", { 38, 26, 2400, 0, 0, 0, false, { .pve = 154 }, {} });
    b.damage(24558, "三星临", { 188, 5, 330, 0, 0, 0, false, { .pve = 154 }, {} });
    b.secondary_damage(37599, "三星临·神兵", { 2, 2, 50, 0, 0, 0, false, { .pve = 154 }, {} });
    b.damage(24824, "天斗旋", { 242, 42, 942, 0, 0, 0, false, { .pve = 154 }, {} });
    b.damage(24811, "兵主逆", { 219, 18, 388, 0, 0, 0, false, { .pve = 154 }, {} });
    // 主段与镇星环均按命中时的卦象读取 24676、24813、24823。
    const auto nine = [&](std::string_view name, int normal, int mountain, int base, int spread, int enhancedBase, int enhancedSpread) {
        b.ranks(name, {normal, mountain});
        b.rank_bases(name, {{base, spread}, {enhancedBase, enhancedSpread}});
        b.pre_damage(name, {.aura = b.buff("山艮"), .stats = {.fragile = 102}, .requires_root = true});
        return Step{.op = Op::StackRankHit, .slot = b.effect(name), .amount = b.buff("山艮"), .rank_offset = 1};
    };
    const auto lin = nine("三星临", 330, 380, 188, 5, 188, 5);
    const auto bing = nine("兵主逆", 388, 446, 219, 18, 220, 18);
    const auto strike = nine("天斗旋", 942, 1083, 242, 42, 245, 44);
    b.dot("知微", "知微(DOT)");
    b.state({ 0, "世降共鸣", 96, 0, 1 }, false);
    b.damage(46241, "世降", { 10, 5, 968, 0, 0, 0, false, { .pve = 154 }, {} });
    // 共鸣只在实际扣除星运时触发，每笔消耗一次，免费变卦不触发。
    const auto spendStars = [&](int amount) {
        return Step{.op = Op::School, .slot = b.effect("世降"), .amount = amount, .extra = b.buff("世降共鸣"),
                    .effect = [](EffectContext &f, const Step &step) {
                        const auto before = f.Resource(0);
                        f.ChangeResource(0, -step.amount);
                        if (f.Resource(0) < before && f.Stacks(step.extra)) f.Hit(step.slot);
                    }};
    };
    b.pulse("连极阵",
            { b.selected("连极阵", b.within(33, b.at(0, 5, 100, b.hit("纵横三才", 1)))),
              b.within(33, b.at(0, 5, 100, b.selected("踏斗", b.selected("知微", b.apply("知微", 1))))),
              b.selected("连极阵", b.within(33, b.at(0, 5, 100, spendStars(5)))) });
    const Step placeLamp{.op = Op::School, .slot = b.buff("灯魂"), .extra = b.buff("连局"),
                         .effect = [](EffectContext &f, const Step &step) {
                             const auto &lamps = f.action->effect_slots;
                             const auto oldest = *std::ranges::min_element(lamps, {}, [&](Slot lamp) {
                                 return f.state.self_buff_expires_at[lamp];
                             });
                             f.SetAura(oldest, 1);
                             f.SetAura(step.slot, 1);
                             if (std::ranges::all_of(lamps, [&](Slot lamp) { return f.Stacks(lamp) > 0; }))
                                 f.SetAura(step.extra, 1);
                         }};
    const std::array lampSlots{b.buff("灯位一"), b.buff("灯位二"), b.buff("灯位三")};
    b.cast("奇门飞宫", 272, 0, 0, { .charges = 3, .range = 20, .effect_slots = lampSlots }, { placeLamp });
    b.cast("连极阵", 400, 24, 0, { .choice = "连极阵" }, { b.apply("连极阵", 1) });
    b.cast("纵横三才", 96, 0, 0, { .required = b.buff("灯魂") }, { b.hit("纵横三才·主动", 1), b.selected("踏斗", b.selected("知微", b.apply("知微", 1))) });
    b.state({0, "列宿游幻化", 80, 0, 1}, true);
    b.cast("列宿游", 400, 24, 0, { .choice = "列宿游" }, { b.apply("列宿游幻化"), b.apply("明灯", 1) });
    b.post_damage("鬼星开穴", { b.when("列宿游幻化", b.hit("列宿游")) });
    b.cast("三星临", 0, 24, 0, {}, { lin, b.advance("知微", 1), b.gain(0, 5), b.selected("神兵附伤", b.proc("三星临·神兵", 256)) });
    b.cast("天斗旋", 80, 24, 24, { .hasted_cd = true, .stance_cast = true, .stance_cooldown = true }, { strike, b.selected(Legendary, b.captured(b.hit("神兵·循环天转"))), b.advance("知微", 1), b.gain(0, 20) });
    b.cast("兵主逆", 80, 24, 0, { .pulses = 3, .spacing = 15, .hasted_cd = true, .distribute_pulses = true, .stance_cast = true, .stance_cooldown = true }, { bing, b.selected(Legendary, b.captured(b.hit("神兵·合灯"))), b.advance("知微", 1), b.gain(0, 5) });
    b.recipe("三星临", "三星临·2%会心", { .critical = 200 }, { "三星临" });
    b.recipe("三星临", "三星临·3%会心", { .critical = 300 }, { "三星临" });
    b.recipe("三星临", "三星临·3%伤害", { .damage = 31 }, { "三星临" });
    b.recipe("三星临", "三星临·4%会心", { .critical = 400 }, { "三星临" });
    b.recipe("三星临", "三星临·4%伤害", { .damage = 41 }, { "三星临" });
    b.recipe("三星临", "三星临·5%伤害", { .damage = 51 }, { "三星临" });
    b.recipe("兵主逆", "兵主逆·3%会心", { .critical = 300 }, { "兵主逆" });
    b.recipe("兵主逆", "兵主逆·3%伤害", { .damage = 31 }, { "兵主逆" });
    b.recipe("兵主逆", "兵主逆·4%会心", { .critical = 400 }, { "兵主逆" });
    b.recipe("兵主逆", "兵主逆·4%伤害", { .damage = 41 }, { "兵主逆" });
    b.recipe("兵主逆", "兵主逆·5%伤害", { .damage = 51 }, { "兵主逆" });
    b.recipe("天斗旋", "天斗旋·2%会心", { .critical = 200 }, { "天斗旋" });
    b.recipe("天斗旋", "天斗旋·3%会心", { .critical = 300 }, { "天斗旋" });
    b.recipe("天斗旋", "天斗旋·3%伤害", { .damage = 31 }, { "天斗旋" });
    b.recipe("天斗旋", "天斗旋·4%会心", { .critical = 400 }, { "天斗旋" });
    b.recipe("天斗旋", "天斗旋·4%伤害", { .damage = 41 }, { "天斗旋" });
    b.recipe("天斗旋", "天斗旋·5%伤害", { .damage = 51 }, { "天斗旋" });
    b.passive("兵主逆", "顺祝", { .damage = 102 });
    b.passive("天斗旋", "顺祝", { .damage = 102 });
    b.passive("天斗旋", "亘天", { .final_damage = 717 });
    b.variant("天斗旋", "亘天", 128, 16, { .hasted_cd = true, .charges = 3, .precombat_cast = true, .stance_cast = true, .stance_cooldown = true }, { strike, b.selected(Legendary, b.captured(b.hit("神兵·循环天转"))), b.advance("知微", 1), b.gain(0, 20) });
    b.set_bonus({ .damage = 102 }, { "兵主逆", "天斗旋" });
    b.state({ 0, "水坎", 320, 0, 1 }, false);
    b.state({ 0, "荧入白", 320, 0, 1 }, false);
    b.state({ 0, "镇星", 0, 0, 1 }, false);
    b.state({ 0, "变卦前水坎", 1, 0, 1 }, false);
    b.state({ 0, "火离", 320, 0, 1 }, false);
    b.state({ 0, "可施展祝由", 320, 0, 1 }, false);
    // 火离施加或刷新时立即打一击，另排十二跳。续跳按施加帧的加速排队，水坎改变时保留已排的帧。
    b.state({ 0, "祝由·火离", 416, 32, 1 }, true, true, true);
    auto &fire = b.definition().auras[b.buff("祝由·火离")];
    fire.scheduled_pulses = 12;
    fire.stance_timing = true;
    b.damage(24454, "卦象·火离", { 7, 4, 240, 0, 0, 0, false, { .pve = 154 }, {} });
    b.damage(42520, "御前星", { 10, 10, 540, 0, 0, 0, false, { .pve = 154 }, {} });
    const auto startDivination = [&](bool water) {
        // 连局中的鬼遁覆盖两个宏入口，强制水坎。普通水坎不附带免费次数。
        return std::vector<Step>{
            b.remove("水坎"), b.remove("火离"), b.remove("山艮"),
            b.remove("免费变卦", 2), b.remove("鬼遁水坎"),
            b.selected("鬼遁", b.when("连局", b.apply("鬼遁水坎"))),
            b.when("鬼遁水坎", b.apply("免费变卦", 2)),
            b.when("鬼遁水坎", b.apply("水坎")),
            b.when("鬼遁水坎", b.apply(water ? "水坎" : "火离"), true),
            b.apply("可施展祝由"), b.selected("荧入白", b.apply("荧入白"))
        };
    };
    b.cast("起火卦", 400, 24, 0, {}, startDivination(false));
    b.cast("祝由·火离",
           0,
           24,
           0,
           { .required = b.buff("可施展祝由"), .forbidden = b.buff("水坎"), .gcd_group = 3, .also_forbidden = b.buff("山艮") },
           { b.remove("可施展祝由"), b.apply("祝由·火离"), b.selected("世降", b.apply("世降共鸣")) });
    b.damage(25031, "焚如·火离", { 10, 6, 360, 0, 0, 0, false, { .pve = 154 }, {} });
    b.pulse("祝由·火离", { b.hit("卦象·火离") });
    // 御前星按起手星运决定可引导的段数，每段扣 10 星运；有世降共鸣时本段先打世降，再打御前星。
    b.cast("御前星",
           80,
           0,
           0,
           { .resource = 0, .cost = 10, .choice = "御前星", .pulses = 30, .spacing = 4, .timing_resource = 0, .pulses_per_point = true, .points_per_pulse = 10, .distribute_pulses = true },
           { spendStars(10), b.hit("御前星") });
    b.post_damage("御前星", { b.selected("踏斗", b.advance("知微", 1)) });
    // 世降命中后把两秒折成当前间隔的整跳，接在队尾，已有跳伤不改帧。
    b.post_damage("世降",
             {
                 { Op::ProlongAura, b.buff("祝由·火离"), 32 }
    });
    b.adjust([](Prepared &p) {
        if (std::ranges::contains(p.config.talents, "御前星")) {
            p.enabled_actions[std::ranges::find(p.skills, "鬼星开穴", &SkillDescriptor::name) - p.skills.begin()] = false;
        }
        if (p.config.precombat) {
            const auto &buffs = p.config.book->buffs;
            auto aura = [&](std::string_view n) { return static_cast<Slot>(std::ranges::find(buffs, n, &BuffDescriptor::name) - buffs.begin()); };
            p.opening = { { Op::Add, aura("灯位一") }, { Op::Add, aura("灯位二") }, { Op::Add, aura("灯位三") },
                          { Op::Add, aura("灯魂"), 3 }, { Op::Add, aura("连局") }, { Op::Add, aura("水坎") }, { Op::Add, aura("可施展祝由") } };
            if (std::ranges::contains(p.config.talents, "镇星入舆")) {
                for (auto n : { "镇星·临", "镇星·兵", "镇星·斗" }) p.opening.push_back({ .op = Op::Add, .slot = aura(n), .duration = 240 });
            }
            if (std::ranges::contains(p.config.talents, "荧入白")) p.opening.push_back({ Op::Add, aura("荧入白") });
            if (std::ranges::contains(p.config.talents, "鬼遁")) {
                p.opening.push_back({ Op::Add, aura("鬼遁水坎") });
                p.opening.push_back({ Op::Add, aura("免费变卦"), 2 });
            }
        }
        // 鬼遁同时把星运初值与上限改到 300；战前起手开启时还会获得两次免费变卦。
        if (std::ranges::contains(p.config.talents, std::string_view{ "鬼遁" })) {
            p.resources[0].initial = p.resources[0].high = 300;
        }
        if (std::ranges::contains(p.config.talents, std::string_view{ "焚如" })) {
            const auto &b = *p.config.book;
            auto aura = std::ranges::find(b.buffs, std::string_view{ "祝由·火离" }, &BuffDescriptor::name) - b.buffs.begin();
            p.pulses[aura][0].slot =
                static_cast<Slot>(std::ranges::find(p.skills, std::string_view{ "焚如·火离" }, &SkillDescriptor::name) -
                                  p.skills.begin());
        }
    });
    b.damage(25174, "灵器", { 3, 1, 260, 0, 0, 0, false, { .pve = 154 } });
    for (auto hit : { "三星临", "天斗旋", "兵主逆" }) b.post_damage(hit, { b.selected("灵器", b.when("连局", b.hit("灵器"))) });
    b.cast("起水卦", 400, 24, 0, { .gcd_group = 1 }, startDivination(true));
    // 两个宏入口对应同一个起卦。对侧也按准备后的秘籍调息计时，不产生第二次施放事件。
    const auto lockOther = [](EffectContext &f, const Step &step) { f.StartCooldown(step.slot); };
    b.post_cast("起水卦", {{.op = Op::School, .slot = b.effect("起火卦"), .effect = lockOther}});
    b.post_cast("起火卦", {{.op = Op::School, .slot = b.effect("起水卦"), .effect = lockOther}});
    // 变卦先检查免费次数：免费时扣标记，否则花 50 星运，再根据这次变卦前的卦象切换状态。
    b.cast("变卦", 0, 8, 0, { .resource = 0, .cost = 50, .choice = "变卦·顺序变卦", .lock = 8, .gcd_group = 2, .capture = b.buff("火离"), .free_cost = b.buff("免费变卦") },
           { b.when("免费变卦", spendStars(50), true), b.remove("免费变卦"), b.remove("鬼遁水坎"), b.when("水坎", b.apply("变卦前水坎")), b.remove("水坎"), b.remove("火离"),
             b.when("山艮", b.apply("水坎")), b.remove("山艮"), b.captured(b.apply("山艮")), b.when("变卦前水坎", b.apply("火离")), b.remove("变卦前水坎"),
             b.selected("荧入白", b.apply("荧入白")) });
    b.base_action("变卦").required_any = { b.buff("水坎"), b.buff("火离"), b.buff("山艮") };
    b.damage(24373, "往者定", { 4, 3, 250, 0, 0, 0, false, { .pve = 154 } });
    b.damage(42509, "太白蚀昴", { 0, 0, 260, 0, 0, 0, false, { .pve = 154 } });
    b.cast("往者定", 224, 24, 0, {}, { b.hit("往者定") });
    b.repeat_hits("往者定", "太白蚀昴", 8, 8, 6);
    b.state({28367, "镇星·临", 480, 0, 1}, false);
    b.state({28368, "镇星·兵", 480, 0, 1}, false);
    b.state({28369, "镇星·斗", 480, 0, 1}, false);
    b.cast("镇星入舆", 400, 8, 0, { .required = b.buff("连局"), .choice = "镇星入舆", .lock = 8, .gcd_group = 4 },
           { b.apply("灯位一"), b.apply("灯位二"), b.apply("灯位三"), b.apply("连极阵"), b.apply("镇星·临"), b.apply("镇星·兵"), b.apply("镇星·斗") });
    for (auto [name, seal, extra, channel] : { std::tuple{"三星临", "镇星·临", "三星临·镇星环", 330},
            {"兵主逆", "镇星·兵", "兵主逆·镇星环", 388}, {"天斗旋", "镇星·斗", "天斗旋·镇星环", 942} }) {
        const int fixed = name == std::string_view("三星临") ? 188 : name == std::string_view("兵主逆") ? 219 : 242;
        const int spread = name == std::string_view("三星临") ? 5 : name == std::string_view("兵主逆") ? 18 : 42;
        b.damage(0, extra, {fixed, spread, channel, 0, 0, 0, false, { .pve = 154, .final_damage = 512 } });
        b.inherit_recipes(extra, name);
        auto follow = std::string_view(name) == "天斗旋" ? strike : std::string_view(name) == "兵主逆" ? bing : lin;
        follow.slot = b.effect(extra);
        const auto &main = school.hits[b.effect(name)];
        auto &copy = school.hits[follow.slot];
        copy.rank_channels = main.rank_channels;
        copy.rank_base_spread = main.rank_base_spread;
        copy.passive = main.passive;
        copy.modifiers = main.modifiers;
        b.pre_damage(extra, {.aura = b.buff("山艮"), .stats = {.fragile = 102}, .requires_root = true});
        b.post_damage(name, { b.when(seal, follow) });
        b.post_damage(extra, { b.apply("镇星"), b.selected("灵器", b.when("连局", b.hit("灵器"))) });
        b.post_cast(name, { b.remove(seal) });
        // 顺祝只延长兵、斗本体每跳，镇星环不另计一次。
        if (name == std::string_view("三星临")) continue;
        for (auto aura : { "水坎", "山艮", "火离", "荧入白", "可施展祝由" }) {
            Step prolong{ .op = Op::ProlongAura, .slot = b.buff(aura), .amount = 48, .choice = "顺祝", .duration = 480 };
            b.post_damage(name, { prolong });
        }
    }
    for (auto n : { "三星临", "兵主逆", "天斗旋", "御前星" }) {
        Step normal = b.when("水坎", b.apply("水卦加速"));
        normal.blocked_by = b.buff("鬼遁水坎");
        auto clearEnhanced = b.when("水坎", b.remove("鬼遁加速"));
        clearEnhanced.blocked_by = b.buff("鬼遁水坎");
        b.post_damage(n, {clearEnhanced, normal, b.when("鬼遁水坎", b.apply("鬼遁加速"))});
    }
    b.on_expiry("水坎", {b.remove("鬼遁水坎")});
    b.secondary_damage(33588, "神兵·合灯", {120, 0, 1052, 0, 0, 0, false, {.pve = 154}});
    b.secondary_damage(33588, "神兵·循环天转", {120, 0, 1347, 0, 0, 0, false, {.pve = 154}});
    b.damage(24870, "鬼星开穴", {26, 38, 742, 0, 0, 0, false, { .pve = 154 } });
    b.school_modifier({ b.buff("荧入白"), 0, { .ignore = 512, .strain_rating = 205 }, "荧入白" });
    b.school_modifier({ b.buff("镇星"), 0, { .attack = 184 } });
    b.pre_damage("御前星", { b.buff("山艮"), 0, { .final_damage = 154 } });
    b.pre_damage("御前星", {.aura = b.buff("山艮"), .stats = {.fragile = 102}, .requires_root = true});
    b.timing_recipe("起卦", "起卦·调息减32帧", "起水卦", -32, 0);
    b.timing_recipe("起卦", "起卦·调息减48帧", "起水卦", -48, 0);
    b.timing_recipe("天斗旋", "天斗旋·调息减16帧", "天斗旋", -16, 0);
    Step fireInLink = b.when("火离", b.apply("祝由·火离"));
    fireInLink.captured = true;
    b.cast("鬼星开穴", 256, 24, 0, { .resource = 0, .cost = 50, .required = b.buff("灯魂"), .capture = b.buff("连局") },
           { spendStars(50), b.hit("鬼星开穴"), b.remove("灯魂", 3), b.remove("灯位一"), b.remove("灯位二"), b.remove("灯位三"),
             b.remove("连局"), b.remove("免费变卦", 2), b.remove("连极阵"), fireInLink });
    b.cast("返闭惊魂", 608, 24, 0, { .gcd_group = 5, .effect_slots = lampSlots }, { placeLamp });
    b.variant("返闭惊魂", "返闭惊魂·延长灯魂", 608, 0, { .gcd_group = 5, .effect_slots = lampSlots },
              { b.when("连局", { Op::ProlongAura, b.buff("灯位一"), 320 }),
                b.when("连局", { Op::ProlongAura, b.buff("灯位二"), 320 }),
                b.when("连局", { Op::ProlongAura, b.buff("灯位三"), 320 }),
                b.when("连局", placeLamp, true) });
    b.recipe("鬼星开穴", "鬼星开穴·5%伤害", { .damage = 51 }, { "鬼星开穴" });
    b.recipe("鬼星开穴", "鬼星开穴·4%伤害", { .damage = 41 }, { "鬼星开穴" });
    b.recipe("鬼星开穴", "鬼星开穴·4%会心", { .critical = 400 }, { "鬼星开穴" });
    b.recipe("鬼星开穴", "鬼星开穴·3%会心", { .critical = 300 }, { "鬼星开穴" });
    b.timing_recipe("返闭惊魂", "返闭惊魂·调息减3秒", "返闭惊魂", -48, 0);
    b.timing_recipe("返闭惊魂", "返闭惊魂·调息减4秒", "返闭惊魂", -64, 0);
    b.recipe("返闭惊魂", "返闭惊魂·延长灯魂", {}, {});
    b.timing_recipe("奇门飞宫", "奇门飞宫·调息减32帧", "奇门飞宫", -32, 0);
    b.timing_recipe("奇门飞宫", "奇门飞宫·调息减16帧", "奇门飞宫", -16, 0);
    b.timing_recipe("起卦", "起卦·调息减32帧", "起火卦", -32, 0);
    b.timing_recipe("起卦", "起卦·调息减48帧", "起火卦", -48, 0);
    b.recipe("变卦", "变卦·顺序变卦", {}, {});
    b.state({0, "葛天八阕", 160, 0, 3}, false);
    b.legendary("葛天八阕", 800, Legendary, {b.apply("葛天八阕", 3)});
    b.no_cooldown_during("天斗旋", "葛天八阕", true, true);
    b.no_cooldown_during("兵主逆", "葛天八阕", false, true);
    for (auto name : {"兵主逆", "天斗旋"}) b.pre_cast(name, {b.remove("葛天八阕")});
    b.legendary_damage({ "三星临", "兵主逆", "三星临·镇星环", "兵主逆·镇星环" });
    b.area({"三星临", "三星临·镇星环"},
           {.center=AreaCenter::Target, .radius=6, .limit=3, .double_limit_aura=b.buff("火离"), .secondary_channel=99});
    b.area({"天斗旋", "天斗旋·镇星环", "兵主逆", "兵主逆·镇星环", "御前星"},
           {.center=AreaCenter::Target, .radius=6, .limit=1, .double_limit_aura=b.buff("火离")});
    b.area({"卦象·火离"}, {AreaCenter::Target, 4, 4});
    b.pre_damage("焚如·火离", {.aura = INVALID_SLOT, .stats = {.damage = 512}, .choice = "焚如", .requires_root = true});
    b.area({"太白蚀昴"}, {AreaCenter::Target, 6, 4});
    b.area({"鬼星开穴"}, {AreaCenter::Target, 6, 4});
    b.cast_range(20, {"三星临", "天斗旋", "兵主逆", "祝由·火离", "御前星", "往者定", "镇星入舆", "鬼星开穴", "返闭惊魂"});
    b.cast_range(33, {"连极阵", "纵横三才"});
    return b.finish();
}
} // namespace JX3DPS::runtime::season50
