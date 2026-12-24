#pragma once
#include <array>
#include <string_view>

namespace JX3DPS::runtime::season50::arena {
// Order matches the persisted effect indexes in catalog.json.
enum Key
{
    Ding,
    Sheng,
    Gu,
    Piao,
    Po,
    Han,
    Jie,
    Jing,
    Xu,
    Li,
    Lei,
    Feng,
    Zuo,
    Qiu,
    Meng,
    Zhen,
    Chan,
    Sui,
    Cang,
    Ling,
    Ce,
    Chun,
    Yun,
    Chao,
    Xiu,
    Jiao,
    TianLuo,
    BaDao,
    YiJin,
    DuJing,
    BingXin,
    JingYu,
    GaiBang,
    QiChun,
    WuXiang,
    MoWen,
    DaoZong,
    PengLai,
    ZangJian,
    FenYing,
    WanLing,
    YanTian,
    DuanShi,
    ZhongHe,
    MieYing,
    BxCrit,
    DjCrit,
    LxCrit,
    TlCrit,
    FyCrit,
    CyCrit,
    GbCrit,
    TcStr,
    YtCrit,
    Root,
    CjQi,
    JcQi,
    QcQi,
    YiZen,
    WuXin,
    JyJi,
    BaEnergy,
    WfMp,
    LsMp,
    TgBlock,
    JcGuard,
    QcGuard,
    BxEvade,
    CjEvade,
    DjGuard,
    GbGuard,
    CyGuard,
    MwGuard,
    PlGuard,
    LxGuard,
    WxGuard,
    BaGuard,
    YtGuard,
    JyStrain,
    Surge,
    PoZhen,
    Mist,
    Num
};

constexpr std::string_view names[] = {
    "仙王蛊鼎",    "圣浴明心",    "号令三军",    "飘黄",        "破甲",        "寒啸千军",    "戒火",
    "劲风",        "虚弱",        "立地成佛",    "撼如雷",      "破风",        "左旋右转",    "秋肃",
    "庄周梦",      "振奋",        "禅语",        "碎星辰",      "破苍穹",      "凌雪阵",      "天策阵",
    "剑纯阵",      "苍云阵",      "朝圣",        "袖气",        "皎素",        "天罗阵",      "霸刀阵",
    "易筋阵",      "毒经阵",      "冰心阵",      "惊羽阵",      "丐帮阵",      "气纯阵",      "无相阵",
    "莫问阵",      "刀宗阵",      "蓬莱阵",      "藏剑阵",      "焚影阵",      "万灵阵",      "衍天阵",
    "段氏阵",      "无方阵",      "刀宗阵·灭影", "冰心阵·破防", "毒经阵·攻击", "凌雪阵·会效", "天罗阵·无双",
    "焚影阵·会效", "苍云阵·破防", "丐帮阵·破防", "天策阵·力道", "衍天阵·攻击", "花间阵",      "藏剑阵·剑气",
    "剑纯阵·回气", "气纯阵·回气", "易筋阵·禅那", "无相阵·心络", "惊羽阵·神机", "霸刀阵·能量", "无方阵·内力",
    "灵素阵·内力", "铁骨阵·格挡", "剑纯阵·攻击", "气纯阵·攻击", "冰心阵·会心", "藏剑阵·会心", "毒经阵·会心",
    "丐帮阵·攻击", "苍云阵·攻击", "莫问阵·破防", "蓬莱阵·会效", "凌雪阵·会心", "无相阵·会心", "霸刀阵·会心",
    "衍天阵·加速", "惊羽阵·无双", "激雷", "破阵势", "逐云隐匿"
};
constexpr int spans[] = {
    480, 128, 960, 480, 160,   240, 240, 224, 400, 320, 28800, 224, 384, 960, 960, 480, 400, 0,  0,  80,
    240, 320, 480, 128, 28800, 160, 64,  64,  480, 80,  80,    160, 480, 320, 80,  80,  64,  64, 80, 80,
    96,  64,  160, 160, 128,   80,  80,  64,  160, 80,  80,    80,  160, 80,  80,  0,   0,   0,  0,  0,
    0,   0,   0,   0,   0,     128, 128, 80,  80,  80,  128,   80,  80,  80,  80,  80,  64,  96, 160, 96, 48, 128
};
// Independent clocks for the different tiers of one owner's formation.
// The catalog carries the timer IDs and validates the frame counts at load.
constexpr auto lockouts = [] {
    std::array<int, Num> frames{};
    frames[WuXiang]  = 240;
    frames[TlCrit]   = 96;
    frames[JyStrain] = 96;
    frames[JyJi]     = 96;
    frames[TcStr]    = 96;
    frames[CyCrit]   = 96;
    frames[YiZen]    = 160;
    frames[BxCrit]   = 160;
    frames[DjCrit]   = 160;
    frames[DuJing]   = 160;
    frames[QcGuard]  = 320;
    frames[PengLai]  = 160;
    frames[LxCrit]   = 160;
    frames[FyCrit]   = 320;
    frames[GbCrit]   = 320;
    frames[Root]     = 240;
    frames[JcQi]     = 96;
    frames[QcQi]     = 96;
    frames[WuXin]    = 160;
    frames[BaEnergy] = 32;
    frames[WfMp]     = 64;
    frames[TgBlock]  = 480;
    frames[MwGuard]  = 320;
    frames[PlGuard]  = 96;
    frames[LxGuard]  = 160;
    frames[WxGuard]  = 240;
    frames[BaGuard]  = 96;
    return frames;
}();

constexpr bool nativePriority(int k)
{
    return k == Sui || k == Cang || k == Feng || k == Xu || k == Lei || k == Surge;
}

constexpr bool sharedEffect(int k)
{
    return k < Ling || (k >= Chao && k <= Jiao) || k == FenYing || k == Surge || k == PoZhen || k == Mist;
}

static_assert(std::size(names) == Num && std::size(spans) == Num);

// Trigger conditions belong to the owner, independently of the recipient scope.
enum class School
{
    Any,
    Physical,
    Magic
};

struct Reaction
{
    int    key;
    School school;
    bool   directOnly = false;
};

constexpr Reaction reactions[] = {
    { DaoZong,  School::Any, true },
    { PengLai,  School::Physical, true },
    { BxCrit,   School::Any      },
    { DjCrit,   School::Magic, true },
    { LxCrit,   School::Any, true },
    { TlCrit,   School::Magic, true },
    { FyCrit,   School::Any      },
    { CyCrit,   School::Physical },
    { GbCrit,   School::Any      },
    { TcStr,    School::Any      },
    { YtCrit,   School::Magic    },
    { CjQi,     School::Physical },
    { JcQi,     School::Physical, true },
    { QcQi,     School::Magic, true },
    { YiZen,    School::Any, true },
    { WuXin,    School::Any      },
    { JyJi,     School::Physical, true },
    { BaEnergy, School::Any, true },
    { WfMp,     School::Any      },
    { LsMp,     School::Any      }
};

constexpr bool isRefund(int k)
{
    return k >= CjQi && k <= TgBlock;
}

constexpr bool isCharge(int k)
{
    return k == ZhongHe || k == BaGuard;
}

constexpr bool stackingFormation(int k)
{
    return k == Chun || k == Yun || k == YiJin || k == GaiBang || k == QiChun || k == TcStr;
}

constexpr bool musicalNote(std::string_view n)
{
    return n == "变宫" || n == "放鹿" || n == "青崖间" ||
           n == "宫" || n == "商" || n == "角" || n == "徵" || n == "羽" || n == "徵·凌冬" || n == "青莲剑·商" ||
           n == "青莲剑·角" || n == "青莲剑·羽" || n == "青莲剑·宫";
}

constexpr bool dragonClaw(std::string_view n)
{
    return n == "守缺式" || n == "捕风式" || n == "捉影式" || n == "拿云式";
}

constexpr bool buildQi(std::string_view n)
{
    // 3403 场的 783 与三环、八荒配对。施展气场附带回气不等于续气招式。
    return n == "三环套月" || n == "八荒归元";
}

constexpr std::array<int, 10> starAttack{ 10, 20, 31, 41, 51, 61, 71, 82, 92, 102 };

} // namespace JX3DPS::runtime::season50::arena
