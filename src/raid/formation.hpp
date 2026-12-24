#pragma once

#include "src/class/common/permanents.hpp"

namespace JX3DPS::runtime::season50::arena {
// Use the recipient's season-50 table, including the separate 天罗诡道
// conversions. This never enables the single-player preset's timed windows.
inline bool ApplyFormation(Config &cfg, const std::string &label, int &majorBonus)
{
    if (label.empty()) {
        return false;
    }
    const auto &book      = *cfg.book;
    const auto  permanent = label + "（常驻）";
    const auto  matches   = [&](const PermanentOption &item) {
        return item.category == "阵法" && (item.name == label || item.name == permanent);
    };
    for (const auto &item : PermanentOptions(book)) {
        if (matches(item)) {
            cfg.permanents["阵法"] = item.name;
            return true;
        }
    }

    // No matching solo entry. Only carry universal strain across schools,
    // using the original integer (e.g. 刀宗 21, not a rounded 2%).
    auto      &a        = cfg.attributes;
    const bool physical = book.info.damage == "Physics";
    for (const auto &item : PermanentOptions(physical ? "内功" : "外功")) {
        if (matches(item) && item.stats.contains("strainBonus")) {
            a.strain_percent += static_cast<int>(item.stats.at("strainBonus"));
            return true;
        }
    }
    if (label == "灵素阵") {
        a.damage_percent += 31;
        return true;
    }
    std::string_view stat;
    if (label == "藏剑阵" && physical) {
        a.attack_percent     += 51;
        a.crit_power_percent += 204;
        stat                  = "身法";
    } else if (label == "惊羽阵") {
        a.strain_percent += 20;
        if (physical) {
            a.overcome_percent += 205;
        }
        stat = "力道";
    } else if ((label == "云裳阵" || label == "离经阵" || label == "相知阵" || label == "补天阵") && book.info.major == "根骨")
    {
        stat = "根骨";
    } else {
        return false;
    }
    // Permanent food and medicine must be included before applying this percentage.
    if (book.info.major == stat) {
        majorBonus = 30;
    }
    return true;
}
} // namespace JX3DPS::runtime::season50::arena
