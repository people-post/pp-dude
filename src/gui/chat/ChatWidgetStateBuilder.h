#pragma once

#include "ai/StructuredTextParser.h"
#include "view/ChatWidgetConfigBuilders.h"
#include "view/ChatWidgetTypes.h"
#include "common/PbrCompat.h"

#include <vector>

namespace pbr {

void ApplyWidgetInits(const std::vector<WidgetInit>& inits, TurnWidgetState& state);

} // namespace pbr
