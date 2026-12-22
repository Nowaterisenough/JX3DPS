#pragma once

#include <algorithm>
#include <array>

#include "book.hpp"

namespace JX3DPS::runtime::season50 {
// Defaults for the level-50 raid preset, in frames. An explicitly configured
// effect replaces its preset windows, including an explicit disabled state.
inline std::vector<TeamWindow> RaidWindows(const Config &config)
{
    using enum TeamEffect;
    std::vector<TeamWindow> windows;
    if (config.raid_full) {
        windows = {
            { Cauldron, 0, 480, 1920 },
            { HanXiao,  0, 240, 480  },
            { ShengYu,  0, 128, 2880 },
            { Drums,    0, 960, 0    },
            { Pollen,   0, 480, 800  },
            { JiaoSu,   0, 160, 1120 }
        };
        if (config.book->info.damage == "Physics") {
            windows.push_back({ ArmorBreak, 0, 160, 480 });
        }
        const auto &formation = config.permanents.at("阵法");
        if (formation == "凌雪阵（常驻）") {
            windows.push_back({ LingXue, 0, 224, 400 });
        }
        if (formation == "蓬莱阵" && config.book->raid.own_formation == formation) {
            windows.push_back({ PengLai, 0, 64, 160 });
        }
        if (formation == "易筋阵（常驻）") {
            windows.push_back({ YiJin, 0, 1600, 1600 });
        }
    }
    const auto &overrides = config.encounter.windows;
    std::erase_if(windows, [&](const TeamWindow &w) {
        return std::ranges::find(overrides, w.effect, &TeamWindow::effect) != overrides.end();
    });
    windows.insert(windows.end(), overrides.begin(), overrides.end());
    return windows;
}

inline int TeamAge(std::span<const TeamWindow> windows, TeamEffect kind, tick_t now)
{
    int elapsed = -1;
    for (const auto &w : windows) {
        if (w.effect == kind) {
            elapsed = std::max(elapsed, w.Age(now));
        }
    }
    return elapsed;
}

inline void ApplyTeamWindows(std::span<const TeamWindow> windows, tick_t now, bool physical, int stacks, Stats &stats)
{
    // One contribution per effect even when two applications overlap.
    std::array<bool, static_cast<size_t>(TeamEffect::Count)> used{};
    for (const auto &w : windows) {
        const auto age = w.Age(now);
        if (age < 0 || std::exchange(used[static_cast<size_t>(w.effect)], true)) {
            continue;
        }
        using enum TeamEffect;
        switch (w.effect) {
            case Cauldron: stats.strain_flat += 2600; break;
            case HanXiao: stats.strain_flat += 3 * stacks; break;
            case ShengYu: stats.strain_flat += 4100; break;
            case Drums: stats.strain_flat += TeamAge(windows, Drums, now) < 480 ? 3400 : 1700; break;
            case Pollen: stats.strain_flat += 1000; break;
            case JiaoSu: stats.power += 51; break;
            case ArmorBreak:
                if (physical) {
                    stats.target_shield_percent -= 102;
                }
                break;
            case LingXue: stats.attack += 102; break;
            case PengLai: stats.attack += 72; break;
            case YiJin: stats.attack += 21 * std::min(5, 1 + age / 24); break;
            case HanRuLei: stats.attack += 51; break;
            case PoFeng:
                if (physical) {
                    stats.shield_flat -= 1150;
                }
                break;
            case JingFeng:
                if (physical) {
                    stats.shield_flat -= 372;
                }
                break;
            case JieHuo: stats.fragile += 21; break;
            case ChaoSheng: stats.strain_flat += 400; break;
            case ZhenFen: stats.overcome_flat += 60; break;
            case ShuKuang: stats.attack += 307; break;
            case HanChang: stats.critical += 1000; break;
            case JiLei:
                stats.attack   += 205;
                stats.overcome += 205;
                break;
            case NongMei:
                stats.overcome_flat += 700;
                stats.ignore        += 205;
                break;
            case HongFa: stats.strain_flat += 400; break;
            case Count: break;
        }
    }
}
} // namespace JX3DPS::runtime::season50
