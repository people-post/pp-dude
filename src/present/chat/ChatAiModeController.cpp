#include "present/chat/ChatAiModeController.h"

#include <utility>

namespace pp::dude::present {

bool ChatAiModeController::On() const {
  return mode_.OnIn(ports_.active_thread());
}

void ChatAiModeController::Enter() {
  if (!ports_.offered()) {
    return;
  }
  if (!On()) {
    if (ports_.editing()) {
      ports_.cancel_edit(); // the edited words go; the field has the draft from before the edit, set aside below
    }
    question_owner_.clear();
    people_draft_ = ports_.draft(); // the message typed for the chat waits while the field asks the AI
    ports_.set_draft(mode_.Enter(ports_.active_thread()));
  }
  ports_.changed();
}

void ChatAiModeController::Leave() {
  if (!On()) {
    return;
  }
  mode_.Leave(ports_.draft());
  ports_.set_draft(std::exchange(people_draft_, std::string()));
  ports_.changed();
}

void ChatAiModeController::Toggle() {
  if (On()) {
    Leave();
  } else {
    Enter();
  }
}

void ChatAiModeController::SetLevel(const AiModeLevel level) {
  if (!On()) {
    return;
  }
  mode_.SetLevel(level);
  ports_.changed();
}

bool ChatAiModeController::EscapeLeaves() const {
  return On() && !ports_.answer_pending();
}

std::string ChatAiModeController::DraftLeavingChat(const std::string& owner, const std::string& current) {
  // The chat switch may reach the drafts before or after the mode followed the new chat (Follow).
  if (mode_.OnIn(owner)) {
    mode_.Exit();
    ports_.changed();
  } else if (owner.empty() || question_owner_ != owner) {
    return current;
  }
  question_owner_.clear();
  return std::exchange(people_draft_, std::string()); // the chat keeps its message; the question goes
}

void ChatAiModeController::ChatHidden() {
  const std::string thread_id = ports_.active_thread();
  if (!On() && (thread_id.empty() || question_owner_ != thread_id)) {
    return;
  }
  mode_.Exit();
  question_owner_.clear();
  ports_.set_draft(std::exchange(people_draft_, std::string()));
  ports_.changed();
}

void ChatAiModeController::Follow() {
  const std::string thread_id = ports_.active_thread();
  const std::string was = mode_.Thread();
  if (mode_.FollowThread(thread_id)) { // another chat: not remembered
    question_owner_ = was;
  }
  if (mode_.OnIn(thread_id) && !ports_.offered()) {
    // The chat lost its AI mode (messaging went down, it became an AI chat): as if switched off.
    mode_.Leave(ports_.draft());
    ports_.set_draft(std::exchange(people_draft_, std::string()));
  }
  ports_.changed();
}

void ChatAiModeController::Reset() {
  mode_.Exit();
  question_owner_.clear();
  people_draft_.clear();
  ports_.changed();
}

bool ChatAiModeController::Send(const std::string& typed) {
  if (!On()) {
    return false;
  }
  if (ports_.no_model()) {
    ports_.show_model_setup(); // the question stays in the field
    return true;
  }
  const std::string question = WithoutAiLiteral(typed);
  if (question.empty()) {
    return true;
  }
  const AiModeSend send = PlanAiModeSend(ports_.with_quote(question), mode_.Level());
  switch (send.route) {
    case AiModeSend::Route::AskLocally:
      ports_.ask_locally(ports_.active_thread(), send.text);
      break;
    case AiModeSend::Route::SendShared:
      ports_.send_shared(send.text);
      break;
    case AiModeSend::Route::Nothing:
      break;
  }
  return true;
}

std::string ChatAiModeController::PutBack(const std::string& thread_id, const std::string& text) const {
  return mode_.OnIn(thread_id) ? WithoutAiLiteral(text) : text;
}

} // namespace pp::dude::present
