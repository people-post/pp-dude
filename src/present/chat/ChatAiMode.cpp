#include "present/chat/ChatAiMode.h"

#include "common/Utilities.h"

#include <cctype>
#include <string_view>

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

std::string WithoutAiLiteral(const std::string& text) {
  const std::string trimmed = util::Trim(text);
  constexpr std::string_view kAi = "@ai";
  if (trimmed.size() < kAi.size()) {
    return text;
  }
  for (size_t i = 0; i < kAi.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(trimmed[i])) != kAi[i]) {
      return text;
    }
  }
  size_t end = kAi.size();
  while (end < trimmed.size() && end < kAi.size() + 2 && trimmed[end] == '+') {
    ++end;
  }
  if (end == trimmed.size()) {
    return ""; // the literal alone
  }
  if (!std::isspace(static_cast<unsigned char>(trimmed[end]))) {
    return text; // "@aim", "@ai+++": not a literal
  }
  return util::Trim(trimmed.substr(end));
}

std::string WithAiModePrefix(const std::string& question, const AiModeLevel level) {
  if (question.empty()) {
    return question;
  }
  return std::string(AiModeToken(level)) + " " + question;
}

AiModeSend PlanAiModeSend(const std::string& question, const AiModeLevel level) {
  if (util::Trim(question).empty()) {
    return {};
  }
  if (level == AiModeLevel::OnlyMe) {
    return {.route = AiModeSend::Route::AskLocally, .text = question};
  }
  return {.route = AiModeSend::Route::SendShared, .text = WithAiModePrefix(question, level)};
}

bool OnlyYouSeesAnswer(const bool from_ai, const bool relay_visible, const bool shared_mode, const bool thread_is_ai) {
  return from_ai && !relay_visible && !shared_mode && !thread_is_ai;
}

bool ChatOffersAiMode(const bool messaging_ready, const bool has_thread, const bool thread_is_ai) {
  return messaging_ready && has_thread && !thread_is_ai;
}

std::string ChatAiMode::Enter(const std::string& thread_id) {
  thread_ = thread_id;
  level_ = AiModeLevel::OnlyMe;
  std::string kept = kept_thread_ == thread_id ? std::move(kept_question_) : std::string();
  kept_thread_.clear();
  kept_question_.clear();
  return kept;
}

void ChatAiMode::Exit() {
  thread_.clear();
  level_ = AiModeLevel::OnlyMe;
  kept_thread_.clear();
  kept_question_.clear();
}

void ChatAiMode::Leave(const std::string& question) {
  const std::string thread = thread_;
  Exit();
  if (!thread.empty() && !question.empty()) {
    kept_thread_ = thread;
    kept_question_ = question;
  }
}

bool ChatAiMode::FollowThread(const std::string& thread_id) {
  if (!kept_thread_.empty() && kept_thread_ != thread_id) {
    kept_thread_.clear();
    kept_question_.clear();
  }
  if (thread_.empty() || thread_ == thread_id) {
    return false;
  }
  Exit();
  return true;
}

} // namespace pp::dude::present
