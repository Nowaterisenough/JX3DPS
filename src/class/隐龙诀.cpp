#include "common/builder.hpp"

namespace JX3DPS::runtime::season50 {

Book 隐龙诀()
{
    Builder b("ylj", "隐龙诀", R"(# https://www.jx3box.com/bps/111142
/use [buff:徵逐] 风·灭虚
/use [buff:徵逐] 绝翳曜明
/cast [buff:血覆黄泉] 幽冥窥月
/cast [nobuff:徵逐|bufftime:徵逐<2] 血覆黄泉
/cast [nobuff:忘断] 日月吴钩
/cast [buff:绝翳曜明] 金戈回澜
/cast [tbuff:飞刃回转] 隐风雷
/cast [tbuff:青山共我] 飞刃回转
/cast [skill_energy:飞刃回转=1] 青山共我
/cast [skill_energy:飞刃回转=2|skill_notin_cd:隐风雷] 飞刃回转
/cast [buff:蹈厉] 寂洪荒
/cast [skill_energy:寂洪荒<3] 乱天狼
/cast 寂洪荒
/cast [skill_cd:乱天狼>2&nobuff:蹈厉] 斩无常
/cast 崔嵬鬼步
/cast 金戈回澜
/cast 星垂平野
)");
    auto &school = b.definition();
    school.info = {school.code, "凌雪", "身法", "Physics", 737, 0, 31};
    school.display_order = 22;
    school.alias = "lx";
    b.preset(3025, {4832, 2177, 257, 3816, 174, 1103, 6440, 0, 696},
             {"寂洪荒·3%伤害", "寂洪荒·4%伤害", "寂洪荒·5%伤害", "寂洪荒·3%会心",
              "乱天狼·4%伤害", "乱天狼·5%伤害", "金戈回澜·4%伤害",
              "隐风雷·3%伤害", "隐风雷·4%伤害", "隐风雷·5%伤害", "隐风雷·4%会心"});
    b.choices({"飞刃回转", "百节", "北阙", "蹈厉", "风骨", "青山共我", "俟命", "渊岳", "忘断", "徵逐", "遗恨"}, {});
    b.default_talents({"飞刃回转", "百节", "北阙", "蹈厉", "风骨", "青山共我", "渊岳", "忘断", "徵逐"});

    b.state({0, "双持", 0, 0, 1}, false);
    b.initial("双持");
    b.state({0, "血覆黄泉", 160, 0, 1}, false);
    b.state({15932, "徵逐", 208, 0, 1}, false);
    b.state({15893, "忘断", 400, 0, 1}, false);
    b.state({16596, "崔嵬鬼步", 96, 0, 1}, false);
    b.state({15927, "百节", 160, 0, 2}, false);
    b.state({0, "洪荒", 128, 0, 2}, false);
    b.state({0, "蹈厉", 104, 0, 1}, false);
    b.state({0, "蹈厉调息", 320, 0, 1}, false);
    b.state({0, "金戈", 96, 0, 1}, false);
    b.state({0, "飞刃回转", 72, 0, 1}, true);
    b.state({0, "飞刃命中", 96, 0, 1}, true);
    b.state({0, "山河渊隙", 160, 8, 1}, true);
    b.state({0, "青山待标记", 160, 0, 1}, false);
    b.state({0, "青山共我", 152, 0, 1}, true);
    b.state({15568, "渊岳", 240, 48, 2}, true, true, true);
    b.state({0, "绝翳曜明", 96, 0, 1}, false);
    b.state({19626, "乍起狂澜", 288, 48, 3}, true);
    const Stats npc{.pve = 379};
    const auto link = b.buff("血覆黄泉");
    b.damage(22170, "星垂平野·一", {50, 1, 375, 1024, 0, 0, true, npc});
    b.damage(22550, "星垂平野·二", {50, 1, 375, 1024, 0, 0, true, npc});
    b.damage(22551, "星垂平野·三", {50, 1, 375, 1024, 0, 0, true, npc});
    b.damage(22298, "星垂平野·链接", {50, 1, 150, 1024, 0, 0, true, npc});
    b.damage(22621, "金戈回澜", {108, 1, 764, 2048, 0, 0, true, npc});
    b.damage(22787, "幽冥窥月", {83, 1, 80, 1024, 0, 0, true, npc});
    b.damage(22398, "铁马冰河", {19, 2, 1562, 1024, 0, 0, true, npc});
    b.damage(22359, "斩无常", {13, 1, 145, 1024, 0, 0, true, npc});
    b.damage(29751, "飞刃回转", {7, 2, 246, 0, 0, 0, true, {.pve = 379 + 614}});
    b.damage(22761, "山河渊隙", {27, 2, 184, 0, 0, 0, true, npc});
    b.damage(34981, "寂洪荒·风骨", {30, 3, 525, 0, 0, 0, true, npc});
    b.damage(22330, "渊岳(DOT)", {1, 0, 714, 0, 5, 48, true, npc});
    b.dot("渊岳", "渊岳(DOT)");
    b.secondary_damage(26980, "乍起狂澜(DOT)", {1, 0, 1161, 0, 6, 48, true, npc});
    b.dot("乍起狂澜", "乍起狂澜(DOT)");

    b.cast("血覆黄泉", 288, 0, 0, {.forbidden = link, .free_cd = b.buff("飞刃命中"), .range = 15},
           {b.remove("双持"), b.apply("血覆黄泉")});
    b.on_expiry("血覆黄泉", {b.apply("双持")});
    b.cast("幽冥窥月", 16, 0, 0, {.required = link, .range = 15},
           {b.hit("幽冥窥月"),
            b.selected("北阙", {.op = Op::SuppressCooldown, .slot = b.effect("血覆黄泉"), .amount = 1024, .extra = link}),
            b.remove("血覆黄泉"), b.apply("双持"), b.selected("徵逐", b.apply("徵逐"))});
    b.cast("铁马冰河", 240, 24, 0, {.required = link, .range = 15}, {b.hit("铁马冰河")});
    b.cast("日月吴钩", 480, 0, 0, {}, {b.selected("忘断", b.apply("忘断"))});
    b.cast("星垂平野", 0, 16, 0, {.chain_window = 64, .range = 6},
           {b.cycle("星垂平野·一", 3), b.when("血覆黄泉", b.hit("星垂平野·链接"))});
    b.cast("金戈回澜", 128, 24, 0, {.range = 6, .range_aura = link, .aura_range = 15},
           {b.hit("金戈回澜"), b.apply("金戈"), b.when("绝翳曜明", b.apply("乍起狂澜"))});
    b.cast("斩无常", 480, 24, 0, {.required = b.buff("双持"), .pulses = 8, .spacing = 8, .range = 6},
           {b.hit("斩无常")});
    // 两层充能，青山可一次补满。场上每个飞刃独立计时，宏读取最晚结束的那一个。
    constexpr std::string_view blades[]{"飞刃一", "飞刃二", "飞刃三", "飞刃四"};
    for (const auto name : blades) {
        b.state({0, name, 72, 8, 3}, true);
        school.auras[b.buff(name)].accelerating_field = true;
        b.pulse(name, {b.within(10, b.hit("飞刃回转"))});
    }
    const Step spawn{.op = Op::SpawnField, .slot = b.buff(blades[0]), .amount = std::size(blades),
                     .extra = b.buff("飞刃回转"), .duration = 72};
    const Step push{.op = Op::AccelerateFields, .slot = spawn.slot, .amount = spawn.amount,
                    .extra = spawn.extra, .duration = 16};
    b.cast("飞刃回转", 720, 24, 0, {.choice = "飞刃回转", .charges = 2, .range = 12}, {spawn});
    b.post_damage("飞刃回转", {b.apply("飞刃命中")});
    b.cast("青山共我", 720, 24, 0, {.choice = "青山共我", .range = 15},
           {b.apply("山河渊隙"), b.apply("青山待标记")});
    b.pulse("山河渊隙", {{.op = Op::Hit, .slot = b.effect("山河渊隙"), .range = 4, .range_origin = b.buff("山河渊隙")}});
    b.post_damage("山河渊隙", {b.when("青山待标记", b.apply("青山共我")), b.remove("青山待标记")});
    b.on_expiry("山河渊隙", {b.remove("青山共我")});

    // Check distance and stance at impact, including each pulse of 乱天狼.
    const auto whip = [&](std::string_view cast, std::string_view offhand, int main_id, int off_id,
                          int base, int spread, int channel, int off_channel, int distant, int off_distant, int weapon) {
        b.damage(main_id, cast, {base, spread, distant, weapon, 0, 0, true, npc});
        b.damage(off_id, offhand, {base, spread, off_distant, 1024, 0, 0, true, npc});
        b.pre_damage(cast, {.aura = INVALID_SLOT, .stacks = 0, .stats = {.channel_override = channel}, .max_distance = 6});
        b.pre_damage(offhand, {.aura = INVALID_SLOT, .stacks = 0, .stats = {.channel_override = off_channel}, .max_distance = 6});
    };
    whip("寂洪荒", "寂洪荒·副手", 22328, 22329, 41, 1, 461, 248, 600, 322, 2048);
    whip("乱天狼", "乱天狼·副手", 22489, 22553, 45, 1, 395, 126, 513, 164, 1024);
    whip("隐风雷", "隐风雷·副手", 22610, 22552, 41, 4, 70, 35, 91, 45, 1024);
    b.cast("乱天狼", 128, 24, 0, {.pulses = 5, .spacing = 7, .range = 12},
           {b.hit("乱天狼"), b.when("双持", b.hit("乱天狼·副手"))});
    b.cast("隐风雷", 320, 0, 0, {.range = 12}, {b.hit("隐风雷"), b.when("双持", b.hit("隐风雷·副手")),
            b.selected("蹈厉", b.when("蹈厉调息", b.apply("蹈厉"), true)),
            b.selected("蹈厉", b.when("蹈厉调息", b.apply("蹈厉调息"), true)), b.when("飞刃回转", push)});
    b.cast("寂洪荒", 64, 24, 0, {.free_cd = b.buff("蹈厉"), .range = 12}, {});
    b.variant("寂洪荒", "风骨", 64, 0, {.free_cd = b.buff("蹈厉"), .charges = 3, .range = 12}, {});
    b.timing_adjustment("俟命", "寂洪荒", -16);
    b.timing_adjustment("渊岳", "寂洪荒", 0, 24);
    b.post_cast("寂洪荒", {b.hit("寂洪荒"), b.when("双持", b.hit("寂洪荒·副手")),
                b.selected("渊岳", b.within(-6, b.apply("渊岳"))), b.selected("百节", b.apply("百节")),
                b.selected("风骨", b.stacks("洪荒", 2, b.hit("寂洪荒·风骨"))),
                b.selected("风骨", {.op = Op::School, .slot = b.buff("洪荒"), .effect = [](EffectContext &f, const Step &s) {
                    f.SetAura(s.slot, f.Stacks(s.slot) == 2 ? -2 : 1);
                }}), b.when("绝翳曜明", b.apply("乍起狂澜"))});
    // 首跳后第一个有伤害且有调息的招式消费标记。已放出的飞刃后续跳伤不能重复重置。
    for (auto name : {"飞刃回转", "寂洪荒", "乱天狼", "隐风雷", "金戈回澜", "斩无常", "铁马冰河"}) {
        b.post_cast(name, {b.selected("青山共我", b.when("青山共我", b.reset(name))),
                           b.selected("青山共我", b.remove("青山共我"))});
    }
    b.cast("崔嵬鬼步", 480, 0, 0, {}, {b.apply("崔嵬鬼步"), b.selected("俟命", b.reset("寂洪荒")),
                                     b.selected("俟命", b.reset("乱天狼"))});
    b.legendary("绝翳曜明", 800, Legendary, {b.apply("绝翳曜明")});
    b.no_cooldown_during("金戈回澜", "绝翳曜明");
    b.no_cooldown_during("寂洪荒", "绝翳曜明");
    b.pre_damage("金戈回澜", {b.buff("绝翳曜明"), 0, {.damage = 307}});
    b.legendary_damage({"星垂平野·一", "星垂平野·二", "星垂平野·三", "寂洪荒", "寂洪荒·副手"});
    b.legendary_proc("寂洪荒", 25784, "寂洪荒·神兵", 307, {0, 2, 50, 0, 0, 0, true, npc});
    b.set_bonus({.damage = 102}, {"寂洪荒", "寂洪荒·副手", "金戈回澜"});
    for (auto hit : {"寂洪荒", "寂洪荒·副手", "隐风雷", "隐风雷·副手", "乱天狼", "乱天狼·副手"}) {
        b.pre_damage(hit, {b.buff("百节"), 1, {.damage = 154}});
        b.pre_damage(hit, {b.buff("百节"), 2, {.damage = 307}});
    }
    for (auto hit : {"寂洪荒", "寂洪荒·副手"}) b.passive(hit, "渊岳", {.damage = 614});
    for (auto hit : {"乱天狼", "乱天狼·副手"}) b.passive(hit, "遗恨", {.damage = 102});
    for (auto &hit : school.hits) {
        if (!hit.channel) continue;
        hit.modifiers.push_back({b.buff("忘断"), 0, {.attack = 154, .strain_rating = 154}});
        hit.modifiers.push_back({b.buff("徵逐"), 0, {.ignore = 614}});
        hit.modifiers.push_back({b.buff("崔嵬鬼步"), 0, {.attack = 154, .critical = 1500, .power = 150}});
    }
    b.recipe("寂洪荒", "寂洪荒·3%伤害", {.damage = 31}, {"寂洪荒", "寂洪荒·副手"});
    b.recipe("寂洪荒", "寂洪荒·4%伤害", {.damage = 41}, {"寂洪荒", "寂洪荒·副手"});
    b.recipe("寂洪荒", "寂洪荒·5%伤害", {.damage = 51}, {"寂洪荒", "寂洪荒·副手"});
    b.recipe("寂洪荒", "寂洪荒·3%会心", {.critical = 300}, {"寂洪荒", "寂洪荒·副手"});
    b.recipe("乱天狼", "乱天狼·4%伤害", {.damage = 41}, {"乱天狼", "乱天狼·副手"});
    b.recipe("乱天狼", "乱天狼·5%伤害", {.damage = 51}, {"乱天狼", "乱天狼·副手"});
    b.recipe("隐风雷", "隐风雷·3%伤害", {.damage = 31}, {"隐风雷", "隐风雷·副手"});
    b.recipe("隐风雷", "隐风雷·4%伤害", {.damage = 41}, {"隐风雷", "隐风雷·副手"});
    b.recipe("隐风雷", "隐风雷·5%伤害", {.damage = 51}, {"隐风雷", "隐风雷·副手"});
    b.recipe("隐风雷", "隐风雷·4%会心", {.critical = 400}, {"隐风雷", "隐风雷·副手"});
    b.recipe("金戈回澜", "金戈回澜·4%伤害", {.damage = 41}, {"金戈回澜"});
    b.area({"星垂平野·一", "星垂平野·二", "星垂平野·三", "斩无常"}, {AreaCenter::Caster, 6, 6});
    b.area({"乱天狼", "乱天狼·副手", "隐风雷", "隐风雷·副手"}, {AreaCenter::Caster, 12, 6});
    b.area({"山河渊隙"}, {AreaCenter::Ground, 4, 10, b.buff("山河渊隙")});
    return b.finish();
}
} // namespace JX3DPS::runtime::season50
