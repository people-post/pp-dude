#pragma once

#include "view/ContextMenuHost.h"

#include <optional>
#include <string>

namespace ui {
class Event;
}

namespace pp::dude::view {

/** An item the user can pass on (an article in a feed list): its `share-text` and `share-url` attributes. */
struct ChatMenuSharedItem {
  std::string text;
  std::string url;
};

/**
 * What a long press / right-click on the chat screen landed on, read from the documents (sidebar.rml sets `session-id`
 * on a chats-list row, the transcript `message-id` on a message row). The menu's items are decided from it outside
 * the view.
 */
struct ChatMenuTarget {
  /** The chats-list row's thread, when the press is inside one; it wins over everything below. */
  std::string session_id;
  /** The nearest item the user can pass on, when it is nearer than any message row. */
  std::optional<ChatMenuSharedItem> shared;
  /** The message row the press is inside, or empty. */
  std::string message_id;
  /** The pointer selection (desktop), or empty. */
  std::string selected_text;
};

ChatMenuTarget ReadChatMenuTarget(const ContextMenuRequest& request);

/**
 * A message hover bar's button click (the wide layout) as a menu request: the button is the target, so the message
 * row is found above it, and the menu opens under it, right-aligned. None when the event has no element.
 */
std::optional<ContextMenuRequest> MessageBarRequest(ui::Event& ev);

} // namespace pp::dude::view
