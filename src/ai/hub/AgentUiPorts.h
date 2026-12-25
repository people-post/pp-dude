#pragma once

#include "config/Config.h"
#include "ai/hub/AgentSession.h"
#include "ai/hub/AgentSessions.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "ai/types/Names.h"

namespace pp::conversation {
class IThreadStore;
} // namespace pp::conversation

namespace pp::dude::ai {

/** Read-only agent turn chrome for chat UI binding. */
struct AgentView {
  bool configured = false;
  /**
   * Configured and able to run a turn from the agent service's point of view.
   * Chat may still require a Brief guest/registered key — see ChatController::AgentCloudReady().
   */
  bool cloud_ready = false;
};

/**
 * Agent read snapshot + imperative ops for ChatController.
 * Application fills from AgentSessions. Clear via BindAgentPorts({}).
 */
struct AgentUiPorts {
  std::function<AgentView()> snapshot;
  std::function<bool()> has_session;
  std::function<void(const AppConfig& config)> configure;
  std::function<void(ToolRegistrationHook hook)> set_tool_registration_hook;
  std::function<Roe<void>(const std::string& approval_id, const std::string& decision,
                          const std::string& decision_label)>
      resume_tool_permission;
  std::function<void(IThreadStore* store)> set_thread_store;
  /** The Home composer's question (no thread); never Full. */
  std::function<SubmitOutcome(const std::string& text, std::optional<std::string> user_payload)> submit;
  /**
   * A question about a chat with people for this device's AI only (a chat's AI mode at Only me): the answer stays on
   * this device, as an `@ai` question's does (AtAiMode::Local).
   */
  std::function<SubmitOutcome(const std::string& thread_id, const std::string& question)> ask_locally;
  /** One question with one prepared image to an AI thread (brief preset only). */
  std::function<SubmitOutcome(const std::string& thread_id, const std::string& text, AgentImageTurn image)>
      submit_image_to_thread;
  /** A news item read in an AI thread: the item's URL and the fixed sentence (AgentSessions::SubmitNewsRead); `retry`:
   *  started from the reader's "Try again". */
  std::function<SubmitOutcome(const std::string& thread_id, const std::string& request_text, const std::string& title,
                              bool retry)>
      submit_news_read;
  /** May a turn start in `thread_id` now (empty: the Home composer)? */
  std::function<TurnStart(const std::string& thread_id)> can_start;
  /** The most thread turns at once now (3 registered, 1 guest): what the queued note says. */
  std::function<size_t()> max_thread_turns;
  /** Stops the turn of `thread_id` only (empty: the Home composer's). */
  std::function<void(const std::string& thread_id)> cancel;
  /** Stops every turn (the app pauses or quits). */
  std::function<void()> cancel_all;
  /** A thread was cleared or closed: the session forgets which brief_AI role answered it last. */
  std::function<void(const std::string& thread_id)> forget_thread;
  /**
   * The Home session's newest turn (raised by each submit). Its events carry the turn they belong to: an event of an
   * older, stopped turn is dropped (it carries no thread to tell it apart otherwise).
   */
  std::function<uint64_t()> home_turn;
  /**
   * A turn runs in `thread_id` (empty: the Home composer). The UI uses it to recover a "busy" it never heard end
   * (B112).
   */
  std::function<bool(const std::string& thread_id)> is_busy;
  /** A turn runs anywhere. */
  std::function<bool()> any_busy;
  std::function<void(std::vector<AgentEvent>& out)> poll_events;
  std::function<void()> wait_for_configure_idle;
  std::function<void(const std::string& entry_id, const std::string& message)> complete_assistant_message;
  std::function<void(const std::string& entry_id, const std::string& message)> set_assistant_display_plain;
};

AgentUiPorts MakeAgentUiPorts(AgentSessions& agent);

} // namespace pp::dude::ai
