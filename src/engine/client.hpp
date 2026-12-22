#pragma once
#include <memory>

#include "src/core/runtime/attribute_gains.hpp"

#include "jx3dps.h"
#include "profile.hpp"
#include "scenarios.hpp"

namespace JX3DPS::engine {
// Native client of the C ABI. No per-hit callbacks cross the ABI.
struct SkillTotal
{
    runtime::Slot skill;
    value_t       damage;
    uint64_t      count, hit, critical, insight, miss;
};

struct BatchResult : runtime::AttributeGainBatch
{
    std::vector<SkillTotal>       skills;
    std::optional<ProfileSummary> profile;
    std::vector<double> dps_series;
    std::vector<uint64_t> histogram;
};

using Handle = std::unique_ptr<jx3dps_engine, decltype(&jx3dps_destroy)>;

inline Handle Create()
{
    Handle handle(jx3dps_create(), jx3dps_destroy);
    if (!handle) {
        throw std::bad_alloc();
    }
    return handle;
}

std::string EncodeEncounter(const runtime::season50::Encounter &plan);
runtime::season50::Encounter DecodeEncounter(std::string_view json);

BatchResult Batch(jx3dps_engine                          *handle,
                  const ScenarioConfig                   &config,
                  std::string_view                        macro,
                  const runtime::BatchOptions            &options,
                  bool                                    collect_skills = false,
                  const runtime::AttributeGainIncrements *increments     = nullptr,
                  bool                                    hotspots       = false,
                  bool                                    charts         = false);
} // namespace JX3DPS::engine
