#pragma once

#include <functional>

#include "src/raid/team.hpp"

class QTabWidget;

namespace desktop::raid_ui {
// Editors only mutate the dialog draft. The roster changes on Apply.
using SaveBuild = std::function<void()>;
void      ValidateLoadouts(const JX3DPS::raid::Json &team);
SaveBuild OutputBuild(QTabWidget *tabs, JX3DPS::raid::Json &member);
SaveBuild SupportBuild(QTabWidget *tabs, JX3DPS::raid::Json &member);
bool      IsBuildField(std::string_view key);
} // namespace desktop::raid_ui
