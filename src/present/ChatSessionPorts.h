#pragma once

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Chat navigation ports for contacts / people-picker. Declared in UI (consumers);
 * Application fills from ChatController. Not a singleton.
 */
struct ChatSessionPorts {
  /** Opens the chat as a tap in the Chats list does (ChatController::OnSelectThread): its route first, on its tab, in
   *  every layout (adaptive-layout AL006), then the chat model takes it. */
  std::function<void(const std::string& thread_id)> select_thread;
  /** Contacts "+" menu, "New group": opens the people picker (one pick = chat, two or more = group). */
  std::function<void()> open_new_group;
  /** Phone "New chat" page, "AI chat": a new chat with the AI (what the desktop "+" menu's first item does). */
  std::function<void()> new_ai_chat;
};

} // namespace pp::dude::present
