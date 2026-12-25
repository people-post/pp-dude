#pragma once

#include <string>

namespace pp::dude::present {

/**
 * Who sees what a question asked in a chat's AI mode brings: exactly the chat's `@ai` levels. The AI gets only the
 * question in each; they differ in what the chat's other people see.
 */
enum class AiModeLevel {
  OnlyMe,      // `@ai`: the answer stays on this device
  ShareAnswer, // `@ai+`: the answer is sent to the chat
  ShareAll,    // `@ai++`: the question and the answer are
};

/** The level's `@ai` literal ("@ai", "@ai+", "@ai++"), as the composer's `@` picker inserts it. */
const char* AiModeToken(AiModeLevel level);
/** The level's word in the view's bindings ("me", "answer", "all"). */
const char* AiModeLevelWord(AiModeLevel level);
/** The level a view word names; OnlyMe for anything else. */
AiModeLevel AiModeLevelOfWord(const std::string& word);

/** `text` without a leading `@ai`, `@ai+` or `@ai++` literal (any case) and the space after it. */
std::string WithoutAiLiteral(const std::string& text);

/**
 * The message a shared level puts out: its literal, a space, then `question`. It always reads back as that level, the
 * question whole (`@ai+` and `@ai++` take any words after them). Only me has no such message: `@ai share …` reads as a
 * share, so its question goes to this device's AI as it is (PlanAiModeSend).
 */
std::string WithAiModePrefix(const std::string& question, AiModeLevel level);

/** What a send in the AI mode does with its question. */
struct AiModeSend {
  enum class Route {
    Nothing,    // an empty question
    AskLocally, // Only me: `text` is the question, for this device's AI (AtAiMode::Local)
    SendShared, // a shared level: `text` is its `@ai+` / `@ai++` message
  };
  Route route = Route::Nothing;
  std::string text;
};
/** The send of `question` (its quote under it) at `level`. */
AiModeSend PlanAiModeSend(const std::string& question, AiModeLevel level);

/**
 * An answer in a chat with people that only this device has: the AI's, kept local (`@ai`, AI mode's Only me), not a
 * shared one (`@ai+` / `@ai++` carry their mode). Its row says "Only you", as a shared answer's says "Shared". In an
 * AI chat every answer is the user's own: none says it.
 */
bool OnlyYouSeesAnswer(bool from_ai, bool relay_visible, bool shared_mode, bool thread_is_ai);

/** A chat that has an AI mode: one with people (1:1 or group), messaging up. An AI chat is the AI already. */
bool ChatOffersAiMode(bool messaging_ready, bool has_thread, bool thread_is_ai);

/**
 * A chat's AI mode (Hongwei 2026-12-24): instead of a panel beside the chat, the chat itself takes the questions for the
 * AI, at the level the user picks. On in one chat at a time, until switched off; leaving the chat switches it off (it
 * is not remembered).
 */
class ChatAiMode {
public:
  bool OnIn(const std::string& thread_id) const { return !thread_.empty() && thread_ == thread_id; }
  AiModeLevel Level() const { return level_; }
  /** The chat it is on in ("" when off). */
  const std::string& Thread() const { return thread_; }

  /** On in `thread_id`, at Only me. Returns the question kept when it was left in this chat (Leave), else "". */
  std::string Enter(const std::string& thread_id);
  /** Off, and nothing kept. */
  void Exit();
  /** Off, keeping `question` (unsent) for Enter in the same chat. */
  void Leave(const std::string& question);
  void SetLevel(AiModeLevel level) { level_ = level; }
  /**
   * The open chat is now `thread_id`: off unless it is the chat the mode is on in, and a question kept for another
   * chat goes. True when that switched it off.
   */
  bool FollowThread(const std::string& thread_id);

private:
  std::string thread_;
  AiModeLevel level_ = AiModeLevel::OnlyMe;
  std::string kept_thread_;
  std::string kept_question_;
};

} // namespace pp::dude::present
