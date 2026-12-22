#include "common/builder.hpp"

namespace JX3DPS::runtime::season50 {

// Accumulate the amount actually paid, preserving overflow across each 90-point threshold.
static void 弩劲(EffectContext &f, const Step &step)
{
    const int paid = f.action->cost;
    const int total = f.Resource(1) + paid;
    f.ChangeResource(0, -paid);
    f.ChangeResource(1, paid - total / 90 * 90);
    if (total >= 90) f.SetAura(step.slot, total / 90);
}

Book 惊羽诀()
{
    Builder b("jyj", "惊羽诀", R"(# https://www.jx3box.com/bps/110564
/use 风·灭虚
/use 烛钧
/cast [tbuff:穿心<2|tbufftime:穿心<3] 穿心弩
/cast 心无旁骛
/cast [buff:烛钧] 追命箭
/cast [buff:心无旁骛|skill_energy:百里追魂=2] 百里追魂
/cast [buff:追命无声] 追命箭
/cast [nobuff:命陨|last_skill:追命箭|弩劲>=45] 暴雨梨花针
/cast 夺魄箭
/cast 裂石弩
/cast 罡风镖法
)");
    auto &school = b.definition();
    school.info = {school.code, "唐门", "力道", "Physics", 584, 184, 0};
    school.display_order = 21;
    school.alias = "jy";
    b.preset(3024, {5418, 1724, 171, 3607, 174, 1195, 6440, 0, 696},
             {"夺魄箭·运功减2帧", "夺魄箭·运功减2帧（二）", "夺魄箭·3%伤害", "夺魄箭·4%伤害",
              "追命箭·调息减1秒", "追命箭·5%伤害", "追命箭·无视防御", "追命箭·无声增伤",
              "暴雨梨花针·5%伤害", "暴雨梨花针·3%会心", "暴雨梨花针·4%会心",
              "穿心弩·5%伤害", "穿心弩·10%伤害", "穿心弩·调息减1秒", "穿心弩·持续时间增加3秒"});
    b.choices({"百里追魂", "寒江夜雨", "箭穿七札", "贯革梨花", "牢甲利兵", "影灭余声", "千里无痕", "秋风散影", "夺魄之威",
               "惊心裂胆", "聚精凝神", "穿杨贯柳"}, {});
    b.default_talents({"百里追魂", "寒江夜雨", "箭穿七札", "贯革梨花", "牢甲利兵", "影灭余声", "千里无痕", "秋风散影", "夺魄之威"});
    b.resource({.name = "神机", .initial = 100, .low = 0, .high = 100, .regen_interval = 16, .regen = 10, .macro_alias = "神机值"});
    b.resource({.name = "弩劲", .initial = 0, .low = 0, .high = 89, .macro_alias = "moon"});
    b.state({3276, "追命无声", 1920, 0, 3}, false);
    b.state({3468, "心无旁骛", 160, 16, 1}, false);
    b.state({7659, "命陨", 480, 0, 1}, false);
    b.state({2237, "穿心", 288, 48, 2}, true, true, true);
    b.state({32054, "寒江夜雨", 160, 0, 1}, false);
    b.state({0, "牢甲利兵", 240, 0, 3}, false);
    b.state({0, "惊心裂胆", 240, 0, 2}, false);
    b.state({0, "贯革梨花", 48, 0, 5}, false);
    b.state({0, "贯革待发", 0, 0, 1}, false);
    b.state({9844, "夺魄之威", 80, 16, 1}, false);
    b.state({0, "专注", 48, 0, 1}, false);
    b.state({9981, "秋风散影", 0, 0, 1}, false);
    b.adjust([](Prepared &p) {
        if (!std::ranges::contains(p.config.talents, "秋风散影")) return;
        const auto &buffs = p.config.book->buffs;
        p.distant_target_aura = static_cast<Slot>(std::ranges::find(buffs, "秋风散影", &BuffDescriptor::name) - buffs.begin());
        p.distant_threshold = 8;
        p.distant_linger = 160;
    });
    b.state({0, "烛钧", 160, 0, 3}, false);
    const auto silent = b.buff("追命无声");
    const Stats npc{.pve = 317};
    b.damage(3121, "罡风镖法", {0, 0, 16, 1024, 0, 0, true, npc});
    b.damage(3222, "孔雀翎", {14, 1, 130, 0, 0, 0, true, npc});
    b.damage(3227, "暴雨梨花针", {52, 5, 182, 0, 0, 0, true, npc});
    b.damage(42439, "夺魄箭", {25, 2, 898, 2048, 0, 0, true, npc});
    b.damage(6920, "追命箭", {114, 12, 919, 3072, 0, 0, true, npc});
    b.damage(6483, "裂石弩", {12, 0, 426, 1024, 0, 0, true, npc});
    b.damage(3187, "逐星箭", {10, 1, 132, 1024, 0, 0, true, npc});
    b.damage(3125, "穿心(DOT)", {1, 0, 642, 0, 6, 48, true, npc});
    b.dot("穿心", "穿心(DOT)");
    // 33870 第四档与箭穿七札的 46018 末档是两条独立的伤害记录，后者不再乘一次 0.7。
    b.damage(33870, "百里追魂·四段", {3, 1, 2224, 3379, 0, 0, true, {.critical = 9000, .pve = 317}});
    b.damage(46018, "百里追魂", {3, 1, 2138, 4608, 0, 0, true, {.critical = 10000, .pve = 317 + 896, .ignore = 922}});
    b.secondary_damage(47037, "贯革梨花", {100, 50, 500, 0, 0, 0, true, npc});
    b.secondary_damage(45919, "影灭余声", {50, 10, 700, 0, 0, 0, true, {.pve = 317, .ignore = 512}});
    b.expected_critical({"影灭余声"});
    b.secondary_damage(3291, "神兵·追命箭", {114, 12, 735, 2458, 0, 0, true, npc});
    b.legendary("烛钧", 800, Legendary, {b.apply("烛钧", 3), b.apply("追命无声")});
    b.cast("心无旁骛", 1440, 0, 0, {}, {b.gain(0, 100), b.apply("追命无声"), b.apply("心无旁骛")});
    b.pulse("心无旁骛", {b.gain(0, 10)});
    b.pulse("夺魄之威", {b.gain(0, 5)});
    b.cast("罡风镖法", 16, 0, 0, {.hasted_cd = true, .range = 25}, {b.hit("罡风镖法")});
    b.cast("孔雀翎", 288, 24, 0, {.range = 25}, {b.hit("孔雀翎")});
    b.cast("穿心弩", 160, 24, 0, {.resource = 0, .cost = 15, .range = 25},
           {b.apply("穿心"), b.selected("牢甲利兵", b.apply("牢甲利兵")),
            b.when("贯革待发", b.hit("贯革梨花")), b.remove("贯革待发")});
    b.cast("裂石弩", 48, 24, 0, {.resource = 0, .cost = 15, .range = 25}, {b.hit("裂石弩")});
    b.cast("逐星箭", 240, 24, 0, {.resource = 0, .cost = 30, .range = 25}, {b.hit("逐星箭")});
    b.variant("逐星箭", "穿杨贯柳", 240, 0, {.range = 25}, {b.hit("逐星箭"), b.reset("追命箭"), b.apply("追命无声")});
    b.cast("夺魄箭", 0, 24, 24, {.resource = 0, .cost = 30, .range = 25, .instant = b.buff("惊心裂胆")},
           {b.hit("夺魄箭"), b.remove("牢甲利兵"), b.remove("惊心裂胆")});
    b.cast("追命箭", 192, 24, 48, {.range = 25, .instant = silent},
           {b.hit("追命箭"), b.selected("影灭余声", b.hits_per_stack("影灭余声", "追命无声")),
            b.remove("追命无声"), b.selected("影灭余声", b.remove("追命无声", 3)),
            b.when("烛钧", b.hit("神兵·追命箭")), b.when("烛钧", b.apply("追命无声")), b.remove("烛钧"),
            b.selected("牢甲利兵", b.gain(0, 25)), b.selected("牢甲利兵", b.apply("牢甲利兵")),
            b.selected("惊心裂胆", b.apply("惊心裂胆")), b.selected("聚精凝神", b.when("心无旁骛", b.reset("追命箭")))});
    b.no_cooldown_during("追命箭", "烛钧", true);
    b.timing_adjustment("牢甲利兵", "追命箭", -96);
    b.cast("暴雨梨花针", 64, 24, 0, {.resource = 0, .cost = 30, .pulses = 5, .spacing = 7, .range = 25},
           {b.hit("暴雨梨花针")});
    b.variant("暴雨梨花针", "贯革梨花", 80, 0, {.resource = 0, .cost = 45, .pulses = 5, .spacing = 7, .range = 25},
              {b.hit("暴雨梨花针"), b.apply("贯革梨花")});
    b.pre_cast("暴雨梨花针", {b.remove("贯革梨花", 5)});
    b.post_cast("暴雨梨花针", {b.apply("命陨"), b.selected("牢甲利兵", b.apply("牢甲利兵")),
                                b.stacks("贯革梨花", 5, b.shorten("穿心弩", 64)),
                                b.stacks("贯革梨花", 5, b.apply("贯革待发"))});
    const Action sniper{.choice = "百里追魂", .charges = 2, .range = 30, .fixed_cast_time = true};
    b.cast("百里追魂", 480, 24, 20, sniper, {b.hit("百里追魂·四段")});
    b.variant("百里追魂", "箭穿七札", 480, 20, sniper, {b.hit("百里追魂")});
    for (auto cast : {"穿心弩", "夺魄箭", "裂石弩", "逐星箭", "暴雨梨花针"}) {
        b.pre_cast(cast, {{.op = Op::School, .slot = silent, .effect = 弩劲}});
    }
    for (auto cast : {"夺魄箭", "追命箭", "逐星箭", "裂石弩", "穿心弩"}) {
        b.post_cast(cast, {b.selected("百里追魂", b.gain(0, 5))});
    }
    b.passive("暴雨梨花针", "贯革梨花", {.ignore = 717});
    for (int n = 1; n <= 4; ++n)
        b.pre_damage("暴雨梨花针", {b.buff("贯革梨花"), n, {.damage = n * 205}});
    b.pre_damage("夺魄箭", {b.buff("牢甲利兵"), 0, {.damage = 410}});
    b.passive("追命箭", "惊心裂胆", {.damage = 102});
    b.pre_damage("追命箭", {silent, 0, {.pve = 512}, "影灭余声"});
    b.set_bonus({.damage = 102}, {"夺魄箭", "暴雨梨花针"});
    b.legendary_damage({"夺魄箭", "暴雨梨花针"});
    b.legendary_proc("夺魄箭", 25775, "夺魄箭·神兵", 205, {0, 2, 50, 0, 0, 0, true, npc});
    for (auto name : {"暴雨梨花针", "夺魄箭", "裂石弩", "逐星箭", "追命箭", "孔雀翎", "百里追魂", "百里追魂·四段", "罡风镖法"}) {
        b.post_damage(name, {b.selected("寒江夜雨", b.when("穿心", b.apply("寒江夜雨"))),
                             b.selected("夺魄之威", b.when("专注", b.apply("夺魄之威"))), b.apply("专注")});
    }
    for (auto &hit : school.hits) {
        if (!hit.channel) continue;
        hit.modifiers.push_back({b.buff("心无旁骛"), 0, {.critical = 1500, .power = 300}});
        hit.modifiers.push_back({b.buff("命陨"), 0, {.attack = 205}});
        hit.modifiers.push_back({b.buff("命陨"), 0, {.attack = 102, .strain_rating = 256}, "千里无痕"});
        hit.modifiers.push_back({b.buff("寒江夜雨"), 0, {.damage = 102}});
        hit.modifiers.push_back({b.buff("夺魄之威"), 0, {.critical = 800, .power = 80}});
        hit.modifiers.push_back({b.buff("秋风散影"), 0, {.critical = 1000, .power = 102}});
    }
    b.timing_recipe("夺魄箭", "夺魄箭·运功减2帧", "夺魄箭", 0, -2);
    b.timing_recipe("夺魄箭", "夺魄箭·运功减2帧（二）", "夺魄箭", 0, -2);
    b.recipe("夺魄箭", "夺魄箭·3%伤害", {.damage = 31}, {"夺魄箭"});
    b.recipe("夺魄箭", "夺魄箭·4%伤害", {.damage = 41}, {"夺魄箭"});
    b.timing_recipe("追命箭", "追命箭·调息减1秒", "追命箭", -16, 0);
    b.recipe("追命箭", "追命箭·4%伤害", {.damage = 41}, {"追命箭"});
    b.recipe("追命箭", "追命箭·5%伤害", {.damage = 51}, {"追命箭"});
    b.recipe("追命箭", "追命箭·无视防御", {.ignore = 205}, {"追命箭"});
    b.recipe("追命箭", "追命箭·无声增伤", {}, {});
    b.pre_damage("追命箭", {silent, 0, {.damage = 205}, "追命箭·无声增伤"});
    b.recipe("暴雨梨花针", "暴雨梨花针·4%伤害", {.damage = 41}, {"暴雨梨花针"});
    b.recipe("暴雨梨花针", "暴雨梨花针·5%伤害", {.damage = 51}, {"暴雨梨花针"});
    b.recipe("暴雨梨花针", "暴雨梨花针·3%会心", {.critical = 300}, {"暴雨梨花针"});
    b.recipe("暴雨梨花针", "暴雨梨花针·4%会心", {.critical = 400}, {"暴雨梨花针"});
    b.recipe("穿心弩", "穿心弩·5%伤害", {}, {"穿心(DOT)"}, 1.05);
    b.recipe("穿心弩", "穿心弩·10%伤害", {}, {"穿心(DOT)"}, 1.10);
    b.timing_recipe("穿心弩", "穿心弩·调息减1秒", "穿心弩", -16, 0);
    b.recipe("穿心弩", "穿心弩·持续时间增加3秒", {}, {});
    b.extra_tick("穿心", "穿心弩·持续时间增加3秒");
    b.area({"孔雀翎"}, {AreaCenter::Target, 6, 3});
    b.area({"裂石弩"}, {AreaCenter::Target, 4, 10});
    b.area({"百里追魂", "百里追魂·四段"}, {AreaCenter::Target, 6, 5});
    return b.finish();
}
} // namespace JX3DPS::runtime::season50
