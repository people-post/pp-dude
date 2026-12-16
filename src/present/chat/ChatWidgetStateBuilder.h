#pragma once

#include "ai/StructuredTextParser.h"
#include "view/ChatWidgetConfigBuilders.h"
#include "view/ChatWidgetTypes.h"
#include "present/types/Names.h"

#include <vector>

namespace pp::dude::present {

void ApplyWidgetInits(const std::vector<WidgetInit>& inits, TurnWidgetState& state);

} // namespace pp::dude::present
