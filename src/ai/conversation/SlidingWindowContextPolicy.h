#pragma once

#include "ai/conversation/IContextPolicy.h"
#include "ai/types/Names.h"

namespace pp::dude::ai {

class SlidingWindowContextPolicy final : public IContextPolicy {
public:
  ContextBuildResult Build(const std::string& system_prompt, const Conversation& conversation,
                           const TranscriptEntry& current_turn, const ContextBudget& budget) const override;
};

} // namespace pp::dude::ai
