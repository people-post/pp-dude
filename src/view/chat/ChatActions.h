#pragma once

#include "view/ContextMenuHost.h"
#include "view/TapAnchor.h"

#include <ui/base/Types.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::view {

/**
 * What the AI answers' own blocks let the user do (buttons, forms, calendars, working sets). Both the "chat" and the
 * "shell" models carry them: an answer shows on the chat page and on Home.
 */
struct ChatAnswerActions {
  std::function<void()> new_message;
  std::function<void(const std::string& entry_id, int index)> send_chat_action;
  std::function<void(const std::string& form_id, const std::string& values_json)> submit_form;
  std::function<void(const std::string& entry_id)> calendar_prev;
  std::function<void(const std::string& entry_id)> calendar_next;
  std::function<void(const std::string& entry_id, const std::string& day)> select_calendar_day;
  std::function<void(const std::string& entry_id, int block)> open_working_set;
};

/**
 * What the chat page lets the user do ("chat" data model): the composer, the transcript's rows, the header and the
 * page's sheets. A row's events carry its message id; the row of a picture being sent (pending-upload-…) is no message,
 * and the actions ignore it. The retry/discard/cancel events of an attachment's send carry the bubble's item id, or ""
 * from the chip above the composer.
 */
struct ChatActions {
  std::function<void()> send_message;
  std::function<void(const std::string& text)> send_suggestion;
  std::function<void(const std::string& text)> send_suggestion_in_chat;
  std::function<void(const std::string& text)> send_example;
  std::function<void(const std::string& id)> send_suggestion_action;
  std::function<void(const std::string& entry_id, int link)> open_chat_link;
  std::function<void()> stop_turn;
  std::function<void()> news_reader_prev;
  std::function<void()> news_reader_next;
  std::function<void()> news_reader_open_original;
  std::function<void()> news_reader_retry;
  std::function<void()> cancel_queued;
  std::function<void(const std::string& message_id, const std::string& emoji)> toggle_reaction;
  std::function<void(const std::string& message_id, const std::string& emoji)> msg_bar_emoji;
  std::function<void(const std::string& message_id)> msg_bar_edit;
  std::function<void(const std::string& message_id)> open_reactors;
  std::function<void(const std::string& emoji)> reactor_remove;
  /** The emoji button: the insert sheet opens at `at` (below the button). */
  std::function<void(ui::Vector2i at)> open_emoji_insert;
  /** The attach button (its menu or card opens on it). */
  std::function<void(const MenuButton& button)> attach_file;
  /** Home's plus: the items of its floating card; none: no card. */
  std::function<std::vector<ContextMenuAction>()> home_attach_menu;
  /** The camera button (its menu opens on it). */
  std::function<void(const MenuButton& button)> attach_capture;
  std::function<void()> voice_mode_toggle;
  /** Whether the microphone may record here now (a held chat records nothing; the pill says why). */
  std::function<bool()> voice_may_record;
  /** The microphone pressed or clicked at the pointer (px), once voice_may_record said yes. */
  std::function<void(float x_px, float y_px)> voice_press;
  std::function<void(float x_px, float y_px)> voice_click;
  std::function<void()> voice_toggle;
  std::function<void()> voice_send;
  std::function<void()> voice_cancel;
  std::function<void(const std::string& message_id)> play_voice;
  std::function<void(const std::string& message_id)> play_audio_file;
  /** The message whose sound a press on its bar seeks ("": none), and the seek begun at `fraction`. */
  std::function<std::string()> audio_seek_target;
  std::function<void(const std::string& message_id, double fraction)> audio_seek_started;
  std::function<void(const std::string& message_id)> show_send_failure;
  std::function<void()> cancel_picking;
  std::function<void(const std::string& id)> retry_attachment_send;
  std::function<void(const std::string& id)> discard_attachment_send;
  std::function<void(const std::string& id)> cancel_attachment_send;
  std::function<void()> remove_image;
  std::function<void()> cancel_quote_reply;
  std::function<void(const std::string& reply_id)> jump_to_quote;
  /** Show more / Show less under a long text message (view/chat/TextFold.h). */
  std::function<void(const std::string& message_id)> toggle_fold;
  std::function<void(const std::string& message_id, int link)> open_message_link;
  std::function<void()> draft_changed;
  std::function<void(const std::string& message_id, int run)> open_mention;
  std::function<void(const std::string& message_id)> open_sender;
  std::function<void(const std::string& message_id)> open_contact_card;
  std::function<void(const std::string& message_id)> open_attachment;
  /** A tap on a read card file drawn as what it holds (TranscriptCardFile). */
  std::function<void(const std::string& message_id)> open_card_file;
  std::function<void(const std::string& message_id)> open_picture;
  std::function<void(const std::string& message_id)> download_attachment;
  std::function<void(const std::string& message_id)> cancel_attachment_download;
  std::function<void(const std::string& message_id)> retry_attachment;
  /** "Ask for it" on a failed card of a received file: ask its sender for the file again. */
  std::function<void(const std::string& message_id)> ask_for_file;
  std::function<void()> clear_history;
  std::function<void()> forget_memory;
  std::function<void()> open_search;
  /** The chat's AI mode: the header's button and the composer's ✕; a level's button ("me", "answer", "all"). */
  std::function<void()> toggle_ai_mode;
  std::function<void()> exit_ai_mode;
  std::function<void(const std::string& level)> set_ai_mode_level;
  std::function<void()> close_search;
  std::function<void(const std::string& message_id)> forward_tap;
  std::function<void()> forward_cancel;
  std::function<void()> forward_next;
  std::function<void()> search_query_changed;
  std::function<void()> search_older;
  std::function<void()> search_newer;
  /** The header's buttons: their menus open at `at` (below the button, right-aligned). */
  std::function<void(ui::Vector2i at)> open_thread_actions_menu;
  std::function<void(ui::Vector2i at)> start_call;
  /** A message hover bar's buttons (the wide layout): the message they are on. */
  std::function<void(const ContextMenuRequest& message)> msg_bar_reply;
  std::function<void(const ContextMenuRequest& message)> msg_bar_forward;
  std::function<void(const ContextMenuRequest& message)> msg_bar_react;
  std::function<void(const ContextMenuRequest& message)> msg_bar_more;
  std::function<void(const std::string& video)> call_back;
  std::function<void()> join_group_call;
  std::function<void()> stranger_add;
  std::function<void()> stranger_block;
  std::function<void()> open_group_members;
  /** The header's name: its sheet opens at `at` (below it). */
  std::function<void(ui::Vector2i at)> open_peer_sheet;
  std::function<void()> sync_with_peer;
  std::function<void()> retry_gap_sync;
  /** The gap banner's other choice: go on without the missing messages. */
  std::function<void()> continue_without_missing;
  std::function<void()> start_new_secure_chat;
  std::function<void()> pause_integrity_only;
  std::function<void()> copy_psk_key;
  std::function<void()> toggle_psk_import;
  std::function<void()> import_psk;
  std::function<void()> verify_psk;
  std::function<void()> rotate_psk_export;
  std::function<void()> load_older_history;
  std::function<void()> retry_peer_dial;
  std::function<void()> messages_scroll;
  std::function<void()> jump_to_latest;
};

/** What the shell's chat parts let the user do ("shell" data model): the chats lists, Home and its edit page. */
struct ChatShellActions {
  std::function<void()> sessions_search_changed;
  /** The AI chats' search: its text changed or was submitted (the model holds it). */
  std::function<void()> ai_sessions_search;
  std::function<void()> toggle_archived;
  std::function<void()> reconnect_account;
  std::function<void()> toggle_archived_ai;
  std::function<void()> sessions_scroll;
  std::function<void()> ai_sessions_scroll;
  std::function<void()> sessions_load_more;
  std::function<void()> new_chat;
  std::function<void()> empty_add_contact;
  /** The new-chat button: its menu opens at `at` (below the button). */
  std::function<void(ui::Vector2i at)> open_new_session_menu;
  std::function<void(const std::string& thread_id)> select_thread;
  std::function<void(int index)> home_open_brief;
  std::function<void()> home_brief_all;
  std::function<void()> home_open_new_people;
  std::function<void()> home_open_security;
  std::function<void()> recovery_reminder_open;
  std::function<void()> recovery_reminder_later;
  std::function<void()> device_removed_relink;
  std::function<void()> device_removed_ok;
  std::function<void()> update_card_open;
  std::function<void()> update_card_later;
  std::function<void(int index)> home_open_favorite;
  std::function<void()> home_open_calls;
  std::function<void()> home_open_chats;
  std::function<void()> home_open_mentions;
  std::function<void()> home_edit_open;
  std::function<void(const std::string& id)> home_widget_remove;
  std::function<void(const std::string& id)> home_widget_add;
  std::function<void(const std::string& id)> home_edit_drag_start;
  /** Edit Home's drag: the held widget's slot (none: no drag), and its move to another slot. */
  std::function<std::optional<size_t>()> home_edit_held_slot;
  std::function<void(size_t slot)> home_edit_move;
  std::function<void()> home_edit_drag_end;
};

} // namespace pp::dude::view
