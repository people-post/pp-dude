#include "ai/conversation/UserMessageFormatter.h"
#include "ai/types/Names.h"

namespace pp::dude::ai {

std::string FormatUserContentForLlm(const TranscriptEntry& entry) {
  if (!entry.user_payload || entry.user_payload->empty()) {
    return entry.user_text;
  }
  return entry.user_text +
         "\n\nStructured action context (supports the user message above; user_text is primary):\n```json\n" +
         *entry.user_payload + "\n```";
}

} // namespace pp::dude::ai
