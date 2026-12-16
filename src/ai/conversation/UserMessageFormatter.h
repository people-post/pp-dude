#pragma once

#include "ai/conversation/ConversationTypes.h"

#include <string>
#include "ai/types/Names.h"

namespace pp::dude::ai {

std::string FormatUserContentForLlm(const TranscriptEntry& entry);

} // namespace pp::dude::ai
