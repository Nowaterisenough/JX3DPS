// Standalone probe for the v8.4 raid tree. The public Trace omits zero grants,
// so use the same translation unit to observe balances around Party::commit.
#include <iostream>
#include <stdexcept>

#include "src/raid/team.hpp"
#include "src/raid/batch.cpp"

namespace arena = JX3DPS::runtime::season50::arena;
namespace raid  = JX3DPS::raid;
using raid::Json;
using Party = arena::Party<true>;

struct Formation
{
    std::string code;
    int key, cooldown, amount;
};

static const Formation formations[] = {
    { "tx", arena::JcQi, 96, 2 }, { "baj", arena::BaEnergy, 32, 1 }, { "zxg", arena::QcQi, 96, 2 }
};

static void check(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

static Json request(const Formation &rule, int seconds)
{
    auto team = raid::Preset(0);
    team["sec"] = seconds;
    team["seed"] = 42;
    team["leaders"][1] = 7;
    team["party"][5] = raid::Member("tl", 6);
    team["party"][6] = raid::Member(rule.code, 7);
    team["party"][7] = raid::Member("mz", 8);
    team["party"][8] = raid::Member("xs", 9);
    team["party"][9] = raid::Member(rule.code, 10);
    auto data = raid::Request(team);
    // Keep the leader's own rotation. Only the audited tier can publish.
    for (auto &member : data.at("party")) {
        auto &out = member.at("out");
        for (auto it = out.begin(); it != out.end();) {
            if (member.at("id") != 7 || it->at(0) != rule.key) it = out.erase(it);
            else ++it;
        }
    }
    return data;
}

static Json natural(const Formation &rule)
{
    auto data = request(rule, 180);
    Party party(data);
    auto &leader = *party.actors.at(6);
    Json linked = Json::array();
    for (const auto &actor : party.actors) {
        if (actor->criticalOwner == &leader) linked.push_back(actor->id);
    }
    party.simulate(0);
    int previous = -rule.cooldown;
    int count = 0;
    for (const auto &e : party.emissions) {
        if (e[1] != rule.key) continue;
        const int frame = e[2];
        check(frame - previous >= rule.cooldown, "natural trigger inside cooldown");
        const auto &source = *party.actors.at(e[8].get<int>() - 1);
        check(std::ranges::any_of(source.sim->Log().Intents(), [&](const auto &hit) {
            return hit.frame == frame - 1 && source.b.skills[hit.skill].name == e[6] &&
                   hit.outcome == JX3DPS::RollResult::DOUBLE;
        }), "missing triggering crit");
        previous = frame;
        ++count;
    }
    check(count > 0, "no natural grants");
    return {{"linkedSlots", linked}, {"verifiedGrants", count}};
}

// Replay observed direct criticals through the attacker. The other DPS seat
// represents the 问水·悟 source in 2788.
static Json sourceReplay(const Formation &rule, const Json &hits)
{
    Party party(request(rule, 1800));
    auto &leader = *party.actors.at(6);
    leader.reset(party.ticks, 0);
    Json routed = Json::object();
    for (const auto &row : hits) {
        const int frame = row[0], school = row[1];
        int id;
        switch (school) {
            case 10062: id = 6; break;
            case 10464: id = 7; break;
            case 10243: id = 8; break;
            case 10002: id = 9; break;
            case 100725: id = 10; break;
            default: throw std::runtime_error("unmapped JCL source");
        }
        auto &actor = *party.actors.at(id - 1);
        // Carry the logged skill ID even for sub-hits outside the support macro.
        const auto name = std::to_string(row[2].get<int>());
        JX3DPS::runtime::DamageIntent intent{};
        intent.skill = actor.b.skills.size();
        intent.outcome = JX3DPS::RollResult::DOUBLE;
        actor.b.skills.push_back({row[2].get<int>(), name});
        actor.b.hits.push_back({.physical = row[3].get<bool>()});
        actor.hit(frame, intent);
        actor.b.hits.pop_back();
        actor.b.skills.pop_back();
        if (party.queue.empty()) continue;
        // Leave room for each grant so full energy cannot conceal a missing route.
        auto &state = leader.sim->MutableState();
        state.qidian = state.energy = state.rage = 99;
        const auto count = party.emissions.size();
        party.commit(frame);
        check(party.emissions.size() == count + 1, "missing or duplicate source grant");
        const auto &e = party.emissions.back();
        check(e[0] == 7 && e[1] == rule.key && e[2] == frame + 1 && e[6] == name && e[7] == 1 && e[8] == id,
              "wrong JCL trigger source or timing");
        const auto key = std::to_string(school);
        routed[key] = routed.value(key, 0) + 1;
    }
    return routed;
}

static Party::Member &start(Party &party, const Formation &rule)
{
    auto &leader = *party.actors.at(6);
    check(leader.reaction && leader.reaction->key == rule.key, "missing fourth tier");
    leader.criticalOwner = nullptr; // Supply the observed triggers once.
    leader.reset(party.ticks, 0);
    return leader;
}

static void boundary(const Formation &rule)
{
    Party party(request(rule, 20));
    auto &leader = start(party, rule);
    auto &state = leader.sim->MutableState();
    const int pools = rule.key == arena::BaEnergy ? 3 : 1;
    const int cap = pools == 3 ? 100 : 10;
    std::array<int *, 3> balances{ &state.qidian, &state.energy, &state.rage };
    for (int slot = 0; slot < pools; ++slot) {
        if (pools == 3) {
            for (int n = 0; n < pools; ++n) state.self_buff_stacks.at(leader.stances[n]) = n == slot;
        }
        const int frame = 2 * rule.cooldown * slot;
        const auto count = party.emissions.size();
        int &balance = *balances[slot];
        balance = cap;
        leader.proc(rule.key, 6, "full");
        leader.proc(rule.key, 7, "simultaneous");
        party.commit(frame);
        check(balance == cap && party.emissions.size() == count, "overflow counted");
        balance = cap - 1;
        leader.proc(rule.key, 8, "early");
        party.commit(frame + rule.cooldown - 1);
        check(balance == cap - 1 && party.emissions.size() == count, "overflow skipped timer");
        leader.proc(rule.key, 7, "ready");
        party.commit(frame + rule.cooldown);
        check(balance == cap && party.emissions.size() == count + 1 && party.emissions.back()[7] == 1,
              "capped gain on cooldown boundary");
    }
    check(party.timerBlocks[6][rule.key] == 2 * pools, "shared timer or duplicate trigger");
}

static Json replay(const Formation &rule, const std::vector<int> &frames)
{
    check(!frames.empty() && frames.front() >= 0 && frames.back() < 28799, "invalid trigger axis");
    Party party(request(rule, std::max(10, frames.back() / 16 + 2)));
    auto &leader = start(party, rule);
    auto &state = leader.sim->MutableState();
    Json grants = Json::array();
    int credited = 0;
    for (int frame : frames) {
        while (state.now <= frame) leader.process(state.now);
        int slot = 0;
        if (rule.key == arena::BaEnergy) {
            int active = 0;
            for (int n = 0; n < 3; ++n) {
                if (state.self_buff_stacks.at(leader.stances[n])) {
                    slot = n;
                    ++active;
                }
            }
            check(active == 1, "ambiguous stance");
        }
        const std::array<int, 3> before{ state.qidian, state.energy, state.rage };
        const int cap = rule.key == arena::BaEnergy ? 100 : 10;
        int amount = std::min(rule.amount, cap - before[slot]);
        leader.proc(rule.key, 7, "JCL");
        const auto count = party.emissions.size();
        party.commit(frame);
        check(leader.readyAt[rule.key] == frame + 1 + rule.cooldown, "wrong cooldown");
        auto expected = before;
        expected[slot] += amount;
        check(expected == std::array<int, 3>{ state.qidian, state.energy, state.rage }, "unexpected balance");
        check(party.emissions.size() == count + (amount > 0), "unexpected emission count");
        if (amount) {
            const auto &e = party.emissions.back();
            check(e[0] == 7 && e[1] == rule.key && e[2] == frame + 1 && e[4] == (1 << 6) && e[7] == amount,
                  "wrong recipient, gain or timing");
        }
        credited += amount;
        grants.push_back({slot, before[slot], amount});
    }
    return {{"credited", credited}, {"overflow", frames.size() * rule.amount - credited}, {"grants", grants}};
}

int main()
{
    try {
        const auto rows = Json::parse(std::cin);
        Json result = {{"replays", Json::array()}};
        for (const auto &rule : formations) {
            boundary(rule);
            result["natural"][rule.code] = natural(rule);
        }
        for (const auto &row : rows) {
            auto it = std::ranges::find(formations, row.at("code").get<std::string>(), &Formation::code);
            check(it != std::end(formations), "invalid formation");
            auto stats = replay(*it, row.at("frames").get<std::vector<int>>());
            if (row.contains("criticals")) stats["routed"] = sourceReplay(*it, row.at("criticals"));
            result["replays"].push_back(std::move(stats));
        }
        std::cout << result.dump() << '\n';
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
