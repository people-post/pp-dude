#pragma once

#include "ai/TurnPlan.h"

#include <optional>
#include <string>
#include "ai/types/Names.h"

namespace pp::dude::ai {

std::optional<TurnPlan> TryBuildPlanFromPayload(const std::string& user_text, const std::string& payload);

} // namespace pp::dude::ai
