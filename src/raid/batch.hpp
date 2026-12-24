#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

namespace JX3DPS::raid {
using Json                     = nlohmann::json;
inline constexpr int Size      = 25;
inline constexpr int MaxRounds = 100000;

struct Control
{
    std::atomic<bool> cancel{};
    std::atomic<int>  completed{};
};

// Owned by one workbench session. The unbuffed simulation has no shared
// state, so changing a teammate need not invalidate every member's result.
struct BaselineCache
{
    struct Entry
    {
        std::string key;
        int64_t     damage = 0;
    };

    std::array<Entry, Size> entries;
};

// The team and its unbuffed counterpart always use the same actor and iteration
// seeds. Only iteration zero has a replay; worker-local counters are integral.
Json Run(const Json &request, int rounds, int workers, bool paired, Control &control, BaselineCache *cache = nullptr);
Json Trace(const Json &request);

// Each worker owns a session. A block reports only its own totals and only
// the block containing iteration zero receives a detailed trace.
class BatchSession
{
public:
    explicit BatchSession(Json request, unsigned baselineMask = ~0u, bool compileRotations = true);
    ~BatchSession();
    Json RunBlock(int start, int count, bool paired);

private:
    struct Impl;
    std::unique_ptr<Impl> state;
};
} // namespace JX3DPS::raid
