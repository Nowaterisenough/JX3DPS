#pragma once
#include "src/class/common/book.hpp"

#include "batch.hpp"

namespace JX3DPS::raid {
const Json          &Catalog();
bool                 MatchesSchool(const Json &rule, const Json &role);
Json                 Preset(int index);
Json                 Member(std::string code, int id);
Json                 SupportOptions(const Json &member);
Json                 SupportBookOptions(const std::string &code, const Json &ids);
const Json          &SupportFoods(bool tank);
Json                 FromSolo(const runtime::season50::Config &config, std::string macro, int id);
// The five seats in each party share one formation. Leaders are stable member IDs.
inline constexpr int ExcludeFormation = -2;
inline constexpr int AllProviders     = -1;
void                 SwapMembers(Json &team, int a, int b);
void                 UpgradeFormations(Json &team);
// Validate all user inputs before dispatch; derive target masks from the roster.
Json                 Request(const Json &team, int excludeId = 0, int excludeEffect = -1);
void                 Validate(const Json &team);
} // namespace JX3DPS::raid
