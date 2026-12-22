#include "common/builder.hpp"

namespace JX3DPS::runtime::season50 {

// 断潮在母招结算时独立判定，不使用母招的会心结果、秘籍或断潮自己的必会心。
static void 触发断潮(EffectContext &f, const Step &s)
{
    const int chance = 3000 + f.PanelCritBasisPoints() + f.Stacks(s.extra) * s.amount +
                       (f.Stacks(s.neutral_buff) ? 1500 : 0);
    if (static_cast<int>(f.Roll() % 10000) < chance) f.Hit(s.slot);
}

static void 叠加莺鸣(EffectContext &f, const Step &s)
{
    const int stacks = f.Stacks(s.slot);
    if (stacks && !f.Stacks(s.extra)) {
        // 超过三秒后续开只刷新当前层数。
        f.SetAura(s.slot, -stacks);
        f.SetAura(s.slot, stacks);
    } else {
        f.SetAura(s.slot, 1);
    }
    f.SetAura(s.extra, 1);
}

// Both sword stances share a resource pool and the same combat clock.
Book 问水诀()
{
    Builder b("wsj", "问水诀", R"(# https://www.jx3box.com/bps/111692
/use [buff:问水诀] 霜塞南还
/use [buff:山居剑意] 风·灭虚
/use [buff:山居剑意&rage<75] 京江北誓
/cast [rage<20] 云栖松
/cast [buff:问水诀&rage>=50] 啸日
/cast [buff:山居剑意&rage<15&nobuff:京江北誓&skill_energy:啸日=2] 啸日
/cast [buff:问水诀] 玉虹贯日
/cast [buff:问水诀] 听雷
/cast [buff:问水诀] 平湖断月
/cast [buff:问水诀] 黄龙吐翠
/cast [buff:问水诀] 九溪弥烟
/cast [buff:山居剑意&nobuff:莺鸣&skill_energy:莺鸣柳=3] 莺鸣柳
/cast [buff:莺鸣连施&bufftime:莺鸣<6&buff:莺鸣<3] 莺鸣柳
/cast [buff:莺鸣=3&bufftime:莺鸣<0.7|buff:山居剑意&rage<15] 莺鸣柳
/cast [buff:京江北誓] 云飞玉皇
/cast [buff:莺鸣=3&nobuff:风来吴山] 风来吴山
/cast [nobuff:九皋鹤野] 鹤归孤山
/cast [nobuff:莺鸣&nobuff:风来吴山&skill_notin_cd:云飞玉皇&rage>=25] 峰插云景
/cast 云飞玉皇
/cast 夕照雷峰
/cast 听雷
)");
    auto &school = b.definition();
    school.info = {school.code, "藏剑", "身法", "Physics", 717, 0, 51};
    school.display_order = 20;
    school.alias = "cj";
    b.preset(3025, {4832, 2118, 342, 3816, 174, 1162, 6440, 0, 696},
             {"听雷·3%伤害", "听雷·4%伤害", "听雷·5%伤害", "听雷·轻剑回气", "啸日·回气",
              "云栖松·调息减10秒（一）", "云栖松·调息减10秒（二）", "云栖松·人偶图绝章",
              "夕照雷峰·运功减2帧", "夕照雷峰·3%伤害", "夕照雷峰·4%伤害", "夕照雷峰·3%会心",
              "云飞玉皇·运功减4帧（一）", "云飞玉皇·运功减4帧（二）", "云飞玉皇·4%伤害", "云飞玉皇·3%会心",
              "鹤归孤山·调息减2秒（一）", "鹤归孤山·调息减2秒（二）", "鹤归孤山·5%伤害",
              "风来吴山·2%伤害", "风来吴山·3%伤害", "风来吴山·4%伤害", "风来吴山·3%会心"});
    b.choices({"叠锋意", "怜光", "岱宗", "层云", "映波锁澜", "造化", "山重水复", "撼岳", "山倾", "截锋", "如风", "宜秋", "碧归"}, {});
    b.default_talents({"叠锋意", "怜光", "岱宗", "层云", "造化", "山重水复", "山倾", "截锋", "如风"});
    b.state({10144, "问水诀", 0, 0, 1}, false);
    b.state({10145, "山居剑意", 0, 0, 1}, false);
    b.initial("问水诀");
    school.default_attributes.light_weapon_gap = 120;
    const auto light = b.buff("问水诀"), heavy = b.buff("山居剑意");
    b.state({1728, "莺鸣", 128, 0, 3}, false);
    const auto ying = b.buff("莺鸣");
    b.resource({.name = "剑气", .initial = 0, .low = 0, .high = 100, .macro_alias = "rage",
                .capacity_aura = ying, .capacity_per_stack = 100});
    b.on_expiry("莺鸣", {b.gain(0, 0)}); // 上限恢复时立即截断溢出的剑气。
    b.state({0, "莺鸣连施", 48, 0, 1}, false);
    b.state({0, "云栖松", 96, 16, 1}, false);
    b.state({0, "云景", 64, 0, 1}, false);
    b.state({0, "九皋鹤野", 112, 0, 5}, false);
    b.state({0, "剑气保护", 32, 0, 1}, false);
    b.state({0, "剑气流失", 0, 16, 1}, false);
    b.initial("剑气流失");
    b.pulse("剑气流失", {b.when("剑气保护", b.gain(0, -2), true)});
    b.state({9714, "雾锁", 240, 0, 1}, false);
    b.state({0, "岱宗", 240, 0, 1}, false);
    b.state({0, "凤鸣", 160, 0, 2}, false);
    b.state({0, "惊雷", 160, 0, 1}, true);
    b.state({0, "如风", 160, 0, 1}, false);
    b.state({0, "截锋", 128, 0, 1}, false);
    b.state({0, "霜塞南还", 96, 0, 1}, false);
    b.state({0, "京江北誓", 96, 0, 1}, false);
    b.state({0, "风来吴山", 128, 8, 1}, false);
    b.state({0, "山重水复", 160, 0, 10}, false);
    b.state({0, "层云", 96, 0, 5}, false);
    b.stance_haste("如风", 82);
    const Stats npc{.pve = 184};
    b.damage(1706, "听雷·轻剑", {14, 1, 826, 1024, 0, 0, true, npc});
    b.damage(1707, "听雷·重剑", {14, 1, 826, 1024, 0, 0, true, npc});
    b.damage(26673, "九溪弥烟", {7, 1, 52, 0, 0, 0, true, npc});
    b.damage(13470, "平湖断月", {6, 0, 52, 1024, 0, 0, true, npc});
    b.damage(13471, "黄龙吐翠", {11, 1, 112, 1024, 0, 0, true, npc});
    b.damage(1590, "梦泉虎跑", {13, 6, 462, 0, 0, 0, true, npc});
    b.damage(1595, "云飞玉皇", {26, 2, 1131, 2048, 0, 0, true, npc});
    b.damage(1594, "云飞玉皇·二段", {23, 2, 339, 2048, 0, 0, true, npc});
    b.damage(2896, "夕照雷峰", {20, 2, 926, 2048, 0, 0, true, npc});
    b.damage(1598, "鹤归孤山", {22, 1, 435, 2048, 0, 0, true, npc});
    b.secondary_damage(30861, "鹤归孤山·山倾", {150, 1, 457, 0, 0, 0, true, npc});
    b.secondary_damage(32967, "九皋鹤野·落剑", {28, 2, 302, 2048, 0, 0, true, npc});
    b.damage(18383, "三柴剑法", {0, 0, 21, 1024, 0, 0, true, npc});
    b.damage(1795, "四季剑法", {0, 0, 32, 1024, 0, 0, true, npc});
    b.damage(1905, "风来吴山·旋转", {12, 0, 602, 2048, 0, 0, true, npc});
    b.damage(18991, "风来吴山", {12, 0, 548, 0, 0, 0, true, npc});
    b.secondary_damage(18299, "断潮", {13, 1, 466, 2048, 0, 0, true, npc});
    b.secondary_damage(29129, "惊雷", {3, 1, 167, 0, 0, 0, true, npc});
    b.secondary_damage(35051, "烟流暮景", {30, 3, 405, 1024, 0, 0, true, npc});
    b.secondary_damage(35051, "玉山揽云", {30, 3, 1026, 1024, 0, 0, true, npc});
    b.legendary("京江北誓", 800, Legendary, {b.gain(0, 20), b.apply("京江北誓")});
    school.actions[b.effect("使用橙武")].required = heavy;
    b.cast("使用轻剑橙武", 800, 0, 0, {.required = light, .choice = Legendary}, {b.apply("霜塞南还")});
    school.items.push_back({"霜塞南还", b.effect("使用轻剑橙武")});
    b.secondary_damage(0, "听雷·橙武", {11, 1, 79, 1024, 0, 0, true, npc});
    b.cast("啸日", 192, 0, 0, {.charges = 2},
           {{Op::ToggleAura, light}, {Op::ToggleAura, heavy}, b.selected("如风", b.apply("如风")), b.selected("啸日·回气", b.gain(0, 10))});
    b.timing_adjustment("如风", "啸日", -96);
    b.cast("云栖松", 1120, 24, 0, {}, {});
    b.variant("云栖松", "云栖松·人偶图绝章", 800, 0, {}, {b.gain(0, 30), b.apply("云栖松")});
    school.variants.back().skill.gcd = 0; // 绝章可在公共调息内施展，也不延长已有的公共调息。
    b.pulse("云栖松", {b.gain(0, 3)});
    b.cast("峰插云景", 240, 0, 0, {.resource = 0, .cost = 10, .required = heavy, .range = 6},
           {b.gain(0, -10), b.apply("云景")});
    b.cast("玉虹贯日", 240, 0, 0, {.required = light, .range = 20}, {b.gain(0, 20)});
    b.cast("平湖断月", 128, 24, 0, {.required = light, .range = 8}, {b.hit("平湖断月"), b.gain(0, 20)});
    b.cast("黄龙吐翠", 128, 24, 0, {.required = light, .range = 8}, {b.hit("黄龙吐翠"), b.gain(0, 20)});
    b.cast("九溪弥烟", 0, 24, 0, {.required = light, .range = 6}, {b.hit("九溪弥烟")});
    b.cast("梦泉虎跑", 480, 24, 0, {.required = light, .pulses = 6, .spacing = 8, .range = 15},
           {b.hit("梦泉虎跑"), b.gain(0, 5)});
    b.cast("听雷", 48, 24, 0, {.range = 6},
           {b.when("问水诀", b.hit("听雷·轻剑")), b.when("问水诀", b.gain(0, 20)),
            b.selected("听雷·轻剑回气", b.when("问水诀", b.gain(0, 15))),
            b.when("山居剑意", b.hit("听雷·重剑")), b.when("霜塞南还", b.hit("听雷·橙武")),
            b.selected("映波锁澜", b.apply("凤鸣", 2)),
            b.selected("撼岳", b.apply("惊雷"))});
    b.cast("莺鸣柳", 1280, 0, 0, {}, {b.apply("莺鸣"), b.gain(0, 135)});
    b.variant("莺鸣柳", "叠锋意", 400, 0, {.charges = 3},
              {{.op = Op::School, .slot = ying, .extra = b.buff("莺鸣连施"), .effect = 叠加莺鸣}, b.gain(0, 135)});
    b.post_cast("莺鸣柳", {b.selected("截锋", b.apply("截锋"))});
    // 在扣除 15 后返还，避免满剑气时先返还被上限截断。
    const auto refund = b.selected("造化", b.at(0, 36, 385, b.gain(0, 2)));
    b.cast("云飞玉皇", 64, 24, 32, {.resource = 0, .cost = 15, .required = heavy, .range = 8, .instant = b.buff("截锋"),
                                   .alternate_instant = b.buff("云景"), .stance_cast = true, .range_aura = b.buff("云景"), .aura_range = 23},
           {b.hit("云飞玉皇"), b.within(4, b.hit("云飞玉皇·二段")), b.gain(0, -15), refund,
            b.when("京江北誓", b.hit("玉山揽云")), b.when("京江北誓", b.gain(0, 20)),
            b.selected("岱宗", b.apply("岱宗")), b.remove("凤鸣"), b.remove("云景")});
    b.cast("夕照雷峰", 0, 24, 24, {.resource = 0, .cost = 15, .required = heavy, .range = 6, .instant = b.buff("截锋"), .stance_cast = true},
           {b.hit("夕照雷峰"), b.gain(0, -15), refund, b.when("京江北誓", b.hit("烟流暮景")),
            b.when("京江北誓", b.gain(0, 20)), b.selected("怜光", b.apply("雾锁")), b.remove("凤鸣")});
    for (auto cast : {"夕照雷峰", "云飞玉皇"}) {
        b.no_cooldown_during(cast, "京江北誓", true);
        b.pre_cast(cast, {b.apply("剑气保护")});
        b.post_cast(cast, {b.when("九皋鹤野", b.hit("九皋鹤野·落剑")),
                           b.when("九皋鹤野", b.shorten("云飞玉皇", 32)), b.remove("九皋鹤野")});
    }
    // 旧宏显式按断潮时保留原有耗气与调息，整份宏不再额外掷骰。
    school.manual_attack = b.effect("断潮");
    b.cast("断潮", 128, 0, 0, {.resource = 0, .cost = 20, .required = heavy, .range = 6},
           {b.hit("断潮"), b.gain(0, -20)});
    b.cast("鹤归孤山", 320, 24, 0, {.resource = 0, .cost = 20, .required = heavy, .range = 15},
           {b.hit("鹤归孤山"), b.gain(0, -20), b.selected("山倾", b.hit("鹤归孤山·山倾")),
            b.selected("山倾", b.apply("九皋鹤野", 5))});
    // 层云 leaves a timed field. Its ticks must not block subsequent sword actions.
    b.cast("风来吴山", 1280, 24, 0, {.resource = 0, .cost = 50, .required = heavy, .pulses = 8, .spacing = 10, .range = 10},
           {b.hit("风来吴山·旋转")});
    b.variant("风来吴山", "层云", 1280, 8, {.resource = 0, .cost = 50, .required = heavy, .range = 10, .fixed_cast_time = true},
              {b.remove("层云", 5), b.apply("风来吴山")});
    b.variant("风来吴山", "碧归", 1280, 0, {.required = heavy, .pulses = 8, .spacing = 10, .range = 10},
              {b.hit("风来吴山·旋转")});
    b.variant("风来吴山", "碧归", 1280, 8, {.required = heavy, .range = 10, .fixed_cast_time = true},
              {b.remove("层云", 5), b.apply("风来吴山")}, "层云");
    b.pre_cast("风来吴山", {b.selected("山重水复", b.apply("山重水复", 10)), {.op = Op::School, .effect = [](EffectContext &f, const Step &) {
        if (f.action->cost) f.ChangeResource(0, -f.action->cost);
    }}});
    b.pulse("风来吴山", {b.within(10, b.hit("风来吴山")), b.apply("层云")});
    // 普攻跟随轻重剑独立计时。切换时取消旧计时，读条中的普攻推迟到读条完成。
    for (auto [timer, hit, stance, interval] : {std::tuple{"轻剑普攻", "三柴剑法", light, 21},
                                               {"重剑普攻", "四季剑法", heavy, 32}}) {
        b.state({0, timer, 0, interval, 1}, false);
        school.auras[b.buff(timer)].stance_timing = true;
        b.pulse(timer, {b.within(4, b.hit(hit))});
        b.post_damage(hit, {b.gain(0, 5)});
        b.pre_cast("啸日", {b.remove(timer)});
        const Step start{.op = Op::School, .slot = b.buff(timer), .condition = stance, .extra = b.effect(hit),
                         .effect = [](EffectContext &f, const Step &s) {
                             if (f.Stacks(s.slot)) return;
                             f.SetAura(s.slot, 1);
                             if (f.state.target_distance <= 4) f.Hit(s.extra);
                         }};
        for (auto cast : {"啸日", "听雷", "九溪弥烟", "梦泉虎跑", "莺鸣柳", "鹤归孤山", "夕照雷峰", "云飞玉皇"})
            b.post_cast(cast, {start});
    }
    for (auto cast : {"玉虹贯日", "平湖断月", "黄龙吐翠"}) b.pre_cast(cast, {b.remove("轻剑普攻")});
    for (auto cast : {"夕照雷峰", "云飞玉皇", "风来吴山"}) b.defer_swing(cast, "重剑普攻");
    // 两段云飞只在第一段掷骰；凤鸣和莺鸣读取该次主伤害结算时的层数。
    for (auto hit : {"云飞玉皇", "夕照雷峰", "听雷·轻剑"}) {
        b.post_damage(hit, {{.op = Op::AutoAttack, .slot = b.effect("断潮"), .amount = 1000, .extra = ying,
                             .neutral_buff = b.buff("凤鸣"), .effect = 触发断潮}});
    }
    b.adjust([](Prepared &p) {
        if (!std::ranges::contains(p.config.talents, "叠锋意")) {
            for (auto &steps : p.post_damage)
                for (auto &s : steps) if (s.effect == 触发断潮) s.amount = 2000;
        }
    });
    // 层云和原地旋转都按命中累计回气。每两次各 5 点给一层，云飞两段共享同一层。
    b.state({0, "碧归回气", 0, 0, 1}, false);
    b.state({0, "碧归", 144, 0, 4}, false);
    for (auto hit : {"风来吴山", "风来吴山·旋转"})
        b.post_damage(hit, {b.when("惊雷", b.hit("惊雷")), b.when("山重水复", b.shorten("风来吴山", 64)),
                            b.remove("山重水复"), b.selected("碧归", b.gain(0, 5)),
                            b.selected("碧归", b.build_charge("碧归回气", 2, "碧归"))});
    for (auto hit : {"夕照雷峰", "云飞玉皇", "云飞玉皇·二段", "鹤归孤山"})
        b.pre_damage(hit, {b.buff("碧归"), 0, {.damage = 307}, "碧归"});
    for (auto cast : {"夕照雷峰", "云飞玉皇", "鹤归孤山"})
        b.post_cast(cast, {b.selected("碧归", b.remove("碧归"))});
    for (int n = 1; n <= 5; ++n) b.pre_damage("风来吴山", {b.buff("层云"), n, {.damage = n * 102}, "层云"});
    for (auto cast : {"云飞玉皇", "夕照雷峰", "鹤归孤山"})
        b.post_cast(cast, {b.selected("叠锋意", b.shorten("莺鸣柳", 24))});
    for (auto &v : school.variants) {
        if (v.slot == b.effect("风来吴山") && v.action.cost > 0)
            v.action.post_cast.push_back(b.selected("叠锋意", b.shorten("莺鸣柳", 24)));
    }
    b.base_action("风来吴山").post_cast.push_back(b.selected("叠锋意", b.shorten("莺鸣柳", 24)));
    for (auto hit : {"云飞玉皇", "云飞玉皇·二段", "夕照雷峰"}) {
        b.resource_modifier(hit, 0, 51, 75, {.damage = 102}, "造化");
        b.resource_modifier(hit, 0, 76, 400, {.damage = 154}, "造化");
        b.pre_damage(hit, {b.buff("凤鸣"), 0, {.critical = 1500, .damage = 154}, "映波锁澜"});
        b.pre_damage(hit, {ying, 0, {.damage = 51}, "截锋"});
    }
    b.pre_damage("断潮", {ying, 0, {.critical = 10000, .damage = 102}, "截锋"});
    for (auto hit : {"听雷·轻剑", "听雷·重剑"}) {
        b.passive(hit, "撼岳", {.critical = 1000, .power = 102});
        b.passive(hit, "映波锁澜", {.damage = 102});
    }
    b.passive("云飞玉皇", "宜秋", {.damage = 102});
    b.passive("云飞玉皇·二段", "宜秋", {.damage = 102});
    b.set_bonus({.damage = 102}, {"云飞玉皇", "云飞玉皇·二段"});
    b.recipe("啸日", "啸日·回气", {}, {});
    b.recipe("云栖松", "云栖松·人偶图绝章", {}, {});
    for (auto name : {"云栖松·调息减10秒（一）", "云栖松·调息减10秒（二）"})
        b.timing_recipe("云栖松", name, "云栖松", -160, 0);
    b.recipe("听雷", "听雷·轻剑回气", {}, {});
    b.recipe("听雷", "听雷·3%伤害", {.damage = 31}, {"听雷·轻剑", "听雷·重剑"});
    b.recipe("听雷", "听雷·5%伤害", {.damage = 51}, {"听雷·轻剑", "听雷·重剑"});
    b.recipe("听雷", "听雷·4%伤害", {.damage = 41}, {"听雷·轻剑", "听雷·重剑"});
    b.timing_recipe("夕照雷峰", "夕照雷峰·运功减2帧", "夕照雷峰", 0, -2);
    b.recipe("夕照雷峰", "夕照雷峰·3%会心", {.critical = 300}, {"夕照雷峰"});
    b.recipe("夕照雷峰", "夕照雷峰·3%伤害", {.damage = 31}, {"夕照雷峰"});
    b.recipe("夕照雷峰", "夕照雷峰·4%伤害", {.damage = 41}, {"夕照雷峰"});
    for (auto name : {"云飞玉皇·运功减4帧（一）", "云飞玉皇·运功减4帧（二）"})
        b.timing_recipe("云飞玉皇", name, "云飞玉皇", 0, -4);
    for (auto name : {"鹤归孤山·调息减2秒（一）", "鹤归孤山·调息减2秒（二）"})
        b.timing_recipe("鹤归孤山", name, "鹤归孤山", -32, 0);
    b.recipe("鹤归孤山", "鹤归孤山·5%伤害", {.damage = 51}, {"鹤归孤山"});
    b.recipe("风来吴山", "风来吴山·2%伤害", {.damage = 20}, {"风来吴山", "风来吴山·旋转"});
    b.recipe("风来吴山", "风来吴山·3%伤害", {.damage = 31}, {"风来吴山", "风来吴山·旋转"});
    b.recipe("风来吴山", "风来吴山·4%伤害", {.damage = 41}, {"风来吴山", "风来吴山·旋转"});
    b.recipe("风来吴山", "风来吴山·3%会心", {.critical = 300}, {"风来吴山", "风来吴山·旋转"});
    b.recipe("云飞玉皇", "云飞玉皇·4%伤害", {.damage = 41}, {"云飞玉皇", "云飞玉皇·二段"});
    b.recipe("云飞玉皇", "云飞玉皇·3%会心", {.critical = 300}, {"云飞玉皇", "云飞玉皇·二段"});
    b.legendary_damage({"听雷·轻剑", "听雷·重剑", "夕照雷峰"});
    for (auto hit : {"三柴剑法", "听雷·轻剑", "听雷·橙武", "平湖断月", "黄龙吐翠", "梦泉虎跑", "九溪弥烟"})
        school.hits[b.effect(hit)].light_weapon = true;
    b.secondary_damage(25785, "听雷·神兵", {0, 2, 50, 0, 0, 0, true, npc});
    b.post_cast("听雷", {b.selected(Legendary, b.when("问水诀", b.proc("听雷·神兵", 37)))});
    b.legendary_proc("云飞玉皇", 25776, "云飞玉皇·神兵", 37, {0, 2, 60, 0, 0, 0, true, npc});
    for (auto hit : {"三柴剑法", "四季剑法", "九皋鹤野·落剑", "鹤归孤山·山倾", "风来吴山·旋转",
                     "听雷·轻剑", "听雷·重剑", "听雷·橙武", "听雷·神兵", "平湖断月", "黄龙吐翠", "梦泉虎跑", "九溪弥烟", "云飞玉皇",
                     "云飞玉皇·二段", "夕照雷峰", "鹤归孤山", "风来吴山", "断潮", "惊雷", "玉山揽云", "烟流暮景", "云飞玉皇·神兵"}) {
        b.post_damage(hit, {b.selected("如风", {Op::ProlongOnCrit, b.buff("如风"), 80})});
        b.pre_damage(hit, {b.buff("雾锁"), 0, {.attack = 205, .ignore = 461}, "怜光"});
        b.pre_damage(hit, {b.buff("岱宗"), 0, {.power = 246}, "岱宗"});
        b.pre_damage(hit, {ying, 0, {.critical = 2000}});
        for (int n = 1; n <= 3; ++n) {
            b.pre_damage(hit, {ying, n, {.critical = 1000 * n - 2000, .uncapped_power = 256 * n}, "叠锋意"});
        }
    }
    b.post_damage("九溪弥烟", {b.gain(0, 5)});
    b.area({"九溪弥烟"}, {AreaCenter::Caster, 6, 10}, {b.gain(0, 5)});
    b.area({"鹤归孤山", "鹤归孤山·山倾"}, {AreaCenter::Target, 6, 10});
    b.area({"风来吴山", "风来吴山·旋转"}, {.center=AreaCenter::Caster, .radius=10, .limit=10, .repeat_triggers=true});
    return b.finish();
}
} // namespace JX3DPS::runtime::season50
