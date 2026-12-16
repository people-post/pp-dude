#pragma once

#include "ai/conversation/Conversation.h"
#include "ai/conversation/ConversationTypes.h"

#include <string>
#include "ai/types/Names.h"

namespace pp::dude::ai {

class IContextPolicy {
public:
  virtual ~IContextPolicy() = default;

  virtual ContextBuildResult Build(const std::string& system_prompt, const Conversation& conversation,
                                   const TranscriptEntry& current_turn, const ContextBudget& budget) const = 0;
};

} // namespace pp::dude::ai
