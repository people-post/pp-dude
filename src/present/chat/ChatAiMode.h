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

/**
 * The message an AI-mode send puts out: the level's literal, a space, then `text`. A text that already opens with an
 * `@ai` literal is left as typed (the user chose by hand); so is an empty one.
 */
std::string WithAiModePrefix(const std::string& text, AiModeLevel level);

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

  /** On in `thread_id`, at Only me. */
  void Enter(const std::string& thread_id);
  void Exit();
  void SetLevel(AiModeLevel level) { level_ = level; }
  /** The open chat is now `thread_id`: off unless it is the chat the mode is on in. True when that switched it off. */
  bool FollowThread(const std::string& thread_id);

private:
  std::string thread_;
  AiModeLevel level_ = AiModeLevel::OnlyMe;
};

} // namespace pp::dude::present
