#pragma once

#include "ai/conversation/ConversationTypes.h"
#include "ai/LlmClient.h"
#include "conversation/types/ThreadMemoryTypes.h"
#include "conversation/types/ThreadRecordTypes.h"

#include <string>
#include <vector>
#include "ai/types/Names.h"

namespace pp::dude::ai {

class ThreadContextPolicy {
public:
  explicit ThreadContextPolicy(ContextBudget budget = DefaultContextBudget());

  ContextBuildResult Build(const std::vector<ThreadMessage>& messages, const std::string& system_prompt,
                           const std::string& current_user_text,
                           const std::optional<std::string>& current_user_payload = std::nullopt,
                           const std::optional<ConversationSummary>& summary = std::nullopt) const;

  /** In-chat @ai: system prompt + the question only. No transcript, no summary. */
  std::vector<ChatMessage> BuildAssistContext(const std::string& prompt) const;

private:
  ContextBudget budget_;
};

} // namespace pp::dude::ai
