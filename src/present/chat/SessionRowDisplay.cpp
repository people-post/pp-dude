#include "present/chat/SessionRowDisplay.h"

#include "view/NavBadgeFormat.h"
#include "view/ViewSystem.h"

namespace pp::dude::present {

// One chats-list row as the RML binds it. Both texts are bound as text ({{session.title}}), so names and message text
// need no escaping here.
SessionDisplayRow ToSessionDisplayRow(const ChatSessionRow& from) {
  SessionDisplayRow row;
  row.id = from.id.c_str();
  row.title = from.title_is_default_ai ? ViewText("chat.new_chat").c_str() : from.title.c_str();
  row.preview = from.preview.c_str();
  row.preview_icon = from.preview_icon.c_str();
  row.preview_empty = from.preview_empty;
  row.avatar_letter = from.avatar_letter.c_str();
  row.avatar_tone = from.avatar_tone;
  row.has_icon = !from.icon_path.empty();
  row.uses_node = from.uses_node;
  row.icon_src = from.icon_path.c_str();
  row.kind = from.kind.c_str();
  row.unread_count = from.unread_count;
  row.unread_display = FormatBadgeCount(from.unread_count).c_str();
  row.date_label = from.date_label.c_str();
  row.active = from.active;
  row.pinned = from.pinned;
  row.muted = from.muted;
  row.unread_dot = from.unread_dot;
  row.mentioned = from.mentioned;
  row.blocked = from.blocked;
  if (from.blocked) {
    row.preview = ViewText("sidebar.blocked_preview").c_str();
    row.preview_icon = "";
  }
  return row;
}

} // namespace pp::dude::present
