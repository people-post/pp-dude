#include "present/chat/ChatAiMode.h"

#include "messaging/AtAiParser.h"

namespace pp::dude::present {

const char* AiModeToken(const AiModeLevel level) {
  switch (level) {
    case AiModeLevel::ShareAnswer:
      return "@ai+";
    case AiModeLevel::ShareAll:
      return "@ai++";
    case AiModeLevel::OnlyMe:
      break;
  }
  return "@ai";
}

const char* AiModeLevelWord(const AiModeLevel level) {
  switch (level) {
    case AiModeLevel::ShareAnswer:
      return "answer";
    case AiModeLevel::ShareAll:
      return "all";
    case AiModeLevel::OnlyMe:
      break;
  }
  return "me";
}

AiModeLevel AiModeLevelOfWord(const std::string& word) {
  if (word == "answer") {
    return AiModeLevel::ShareAnswer;
  }
  if (word == "all") {
    return AiModeLevel::ShareAll;
  }
  return AiModeLevel::OnlyMe;
}

std::string WithAiModePrefix(const std::string& text, const AiModeLevel level) {
  if (text.empty() || pp::messaging::ParseAtAiPrefix(text).is_ai_invoke) {
    return text;
  }
  return std::string(AiModeToken(level)) + " " + text;
}

bool OnlyYouSeesAnswer(const bool from_ai, const bool relay_visible, const bool shared_mode, const bool thread_is_ai) {
  return from_ai && !relay_visible && !shared_mode && !thread_is_ai;
}

bool ChatOffersAiMode(const bool messaging_ready, const bool has_thread, const bool thread_is_ai) {
  return messaging_ready && has_thread && !thread_is_ai;
}

void ChatAiMode::Enter(const std::string& thread_id) {
  thread_ = thread_id;
  level_ = AiModeLevel::OnlyMe;
}

void ChatAiMode::Exit() {
  thread_.clear();
  level_ = AiModeLevel::OnlyMe;
}

bool ChatAiMode::FollowThread(const std::string& thread_id) {
  if (thread_.empty() || thread_ == thread_id) {
    return false;
  }
  Exit();
  return true;
}

} // namespace pp::dude::present
