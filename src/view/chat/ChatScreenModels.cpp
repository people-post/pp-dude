#include "view/chat/ChatScreenModels.h"

#include "view/ContextMenuHost.h"
#include "view/DataEvent.h"
#include "view/RmlVariantHelpers.h"
#include "view/TapAnchor.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatMenuTarget.h"
#include "view/chat/VoiceBubbleMarkup.h"
#include "view/shell/DataModelHost.h"

#include <ui/base/SystemInterface.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/Event.h>

#include <string>
#include <type_traits>
#include <utility>

namespace pp::dude::view {

namespace {

/** Calls `f` with `args`; an unset action does nothing. */
template <typename F, typename... A>
void Run(const F& f, A&&... args) {
  if constexpr (std::is_constructible_v<bool, const F&>) {
    if (!static_cast<bool>(f)) {
      return;
    }
  }
  f(std::forward<A>(args)...);
}

/** An event whose arguments are `Args` (DataEvent) runs `handler` with them. */
template <typename... Args, typename F>
void Bind(ui::DataModelConstructor& ctor, const char* name, F handler) {
  ctor.BindEventCallback(
      name, DataEvent<Args...>([handler = std::move(handler)](const Args&... args) { Run(handler, args...); }));
}

/** An event that carries an item id, or none (""). */
void BindItemId(ui::DataModelConstructor& ctor, const char* name, std::function<void(const std::string&)> handler) {
  ctor.BindEventCallback(name,
                         [handler = std::move(handler)](ui::DataModelHandle, ui::Event&, const ui::VariantList& args) {
                           Run(handler, EventArgAsString(args, 0).value_or(std::string()));
                         });
}

/** An event the view reads itself (where it happened, the pointer). */
template <typename F>
void At(ui::DataModelConstructor& ctor, const char* name, F handler) {
  ctor.BindEventCallback(name, DataEventAt(std::move(handler)));
}

/** A search box's submit: the box lets go of the focus and the on-screen keyboard goes down. */
void DismissKeyboard(ui::Event& ev) {
  if (ui::Context* context = ev.GetTargetElement() ? ev.GetTargetElement()->GetContext() : nullptr) {
    if (ui::Element* focused = context->GetFocusElement()) {
      focused->Blur();
    }
  }
  if (ui::SystemInterface* system = ui::GetSystemInterface()) {
    system->DeactivateKeyboard();
  }
}

void BindAnswerEvents(ui::DataModelConstructor& ctor, const ChatAnswerActions& answers) {
  Bind(ctor, "new_message", answers.new_message);
  Bind<std::string, int>(ctor, "send_chat_action", answers.send_chat_action);
  Bind<std::string, std::string>(ctor, "submit_form", answers.submit_form);
  Bind<std::string>(ctor, "calendar_prev", answers.calendar_prev);
  Bind<std::string>(ctor, "calendar_next", answers.calendar_next);
  Bind<std::string, std::string>(ctor, "select_calendar_day", answers.select_calendar_day);
  Bind<std::string, int>(ctor, "open_working_set", answers.open_working_set);
}

} // namespace

bool RegisterChatModel(ui::Context* context, ChatScreenState& state, ChatActions actions, ChatAnswerActions answers,
                       VoicePressFollow& voice_follow, VoiceSeekDrag& seek_drag) {
  return DataModelHost::Instance().Register(
      context, "chat",
      [&state, a = std::move(actions), answers = std::move(answers), &voice_follow,
       &seek_drag](ui::DataModelConstructor& ctor) {
        BindChatScreenState(ctor, state);
        Bind(ctor, "send_message", a.send_message);
        Bind<std::string>(ctor, "send_suggestion", a.send_suggestion);
        Bind<std::string>(ctor, "send_suggestion_in_chat", a.send_suggestion_in_chat);
        Bind<std::string>(ctor, "send_example", a.send_example);
        Bind<std::string>(ctor, "send_suggestion_action", a.send_suggestion_action);
        Bind<std::string, int>(ctor, "open_chat_link", a.open_chat_link);
        Bind(ctor, "stop_turn", a.stop_turn);
        Bind(ctor, "news_reader_prev", a.news_reader_prev);
        Bind(ctor, "news_reader_next", a.news_reader_next);
        Bind(ctor, "news_reader_open_original", a.news_reader_open_original);
        Bind(ctor, "news_reader_retry", a.news_reader_retry);
        Bind(ctor, "cancel_queued", a.cancel_queued);
        Bind<std::string, std::string>(ctor, "toggle_reaction", a.toggle_reaction);
        Bind<std::string, std::string>(ctor, "msg_bar_emoji", a.msg_bar_emoji);
        Bind<std::string>(ctor, "msg_bar_edit", a.msg_bar_edit);
        Bind<std::string>(ctor, "open_reactors", a.open_reactors);
        Bind<std::string>(ctor, "reactor_remove", a.reactor_remove);
        At(ctor, "open_emoji_insert", [f = a.open_emoji_insert](ui::Event& ev) { Run(f, MenuPositionBelowEvent(ev)); });
        At(ctor, "attach_file", [f = a.attach_file](ui::Event& ev) { Run(f, MenuButtonOf(ev)); });
        At(ctor, "home_attach_menu", [f = a.home_attach_menu](ui::Event& ev) {
          if (std::vector<ContextMenuAction> items = f ? f() : std::vector<ContextMenuAction>{}; !items.empty()) {
            ContextMenuHost::Instance().ShowActionsPopoverLeftAligned(ev.GetCurrentElement(), std::move(items));
          }
        });
        At(ctor, "attach_capture", [f = a.attach_capture](ui::Event& ev) { Run(f, MenuButtonOf(ev)); });
        Bind(ctor, "voice_mode_toggle", a.voice_mode_toggle);
        At(ctor, "voice_press", [may = a.voice_may_record, f = a.voice_press, &voice_follow](ui::Event& ev) {
          if (may && may()) {
            voice_follow.Arm(ev);
            const PointerPx at = PointerOf(ev);
            Run(f, at.x, at.y);
          }
        });
        At(ctor, "voice_click", [may = a.voice_may_record, f = a.voice_click](ui::Event& ev) {
          if (may && may()) {
            const PointerPx at = PointerOf(ev);
            Run(f, at.x, at.y);
          }
        });
        Bind(ctor, "voice_toggle", a.voice_toggle);
        Bind(ctor, "voice_send", a.voice_send);
        Bind(ctor, "voice_cancel", a.voice_cancel);
        Bind<std::string>(ctor, "play_voice", a.play_voice);
        Bind<std::string>(ctor, "play_audio_file", a.play_audio_file);
        At(ctor, "audio_seek_press",
           [target = a.audio_seek_target, started = a.audio_seek_started, &seek_drag](ui::Event& ev) {
             const std::string message_id = target ? target() : std::string();
             if (message_id.empty()) {
               return;
             }
             if (const std::optional<double> fraction = seek_drag.Begin(ev, VoiceElementKey(message_id))) {
               Run(started, message_id, *fraction);
             }
           });
        Bind<std::string>(ctor, "show_send_failure", a.show_send_failure);
        Bind(ctor, "cancel_picking", a.cancel_picking);
        BindItemId(ctor, "retry_attachment_send", a.retry_attachment_send);
        BindItemId(ctor, "discard_attachment_send", a.discard_attachment_send);
        BindItemId(ctor, "cancel_attachment_send", a.cancel_attachment_send);
        Bind(ctor, "remove_image", a.remove_image);
        Bind(ctor, "cancel_quote_reply", a.cancel_quote_reply);
        Bind<std::string>(ctor, "jump_to_quote", a.jump_to_quote);
        Bind<std::string>(ctor, "toggle_fold", a.toggle_fold);
        Bind<std::string, int>(ctor, "open_message_link", a.open_message_link);
        Bind(ctor, "draft_changed", a.draft_changed);
        Bind<std::string, int>(ctor, "open_mention", a.open_mention);
        Bind<std::string>(ctor, "open_sender", a.open_sender);
        Bind<std::string>(ctor, "open_contact_card", a.open_contact_card);
        Bind<std::string>(ctor, "open_attachment", a.open_attachment);
        Bind<std::string>(ctor, "open_card_file", a.open_card_file);
        Bind<std::string>(ctor, "open_picture", a.open_picture);
        Bind<std::string>(ctor, "download_attachment", a.download_attachment);
        Bind<std::string>(ctor, "cancel_attachment_download", a.cancel_attachment_download);
        Bind<std::string>(ctor, "retry_attachment", a.retry_attachment);
        Bind<std::string>(ctor, "ask_for_file", a.ask_for_file);
        Bind(ctor, "clear_history", a.clear_history);
        Bind(ctor, "forget_memory", a.forget_memory);
        Bind(ctor, "open_search", a.open_search);
        Bind(ctor, "toggle_ai_mode", a.toggle_ai_mode);
        Bind(ctor, "exit_ai_mode", a.exit_ai_mode);
        Bind<std::string>(ctor, "set_ai_mode_level", a.set_ai_mode_level);
        Bind(ctor, "close_search", a.close_search);
        Bind<std::string>(ctor, "forward_tap", a.forward_tap);
        Bind(ctor, "forward_cancel", a.forward_cancel);
        Bind(ctor, "forward_next", a.forward_next);
        Bind(ctor, "search_query_changed", a.search_query_changed);
        Bind(ctor, "search_older", a.search_older);
        Bind(ctor, "search_newer", a.search_newer);
        At(ctor, "open_thread_actions_menu",
           [f = a.open_thread_actions_menu](ui::Event& ev) { Run(f, MenuPositionBelowRightAlignedEvent(ev)); });
        At(ctor, "start_call", [f = a.start_call](ui::Event& ev) { Run(f, MenuPositionBelowRightAlignedEvent(ev)); });
        At(ctor, "msg_bar_reply", [f = a.msg_bar_reply](ui::Event& ev) {
          if (const std::optional<ContextMenuRequest> message = MessageBarRequest(ev)) {
            Run(f, *message);
          }
        });
        At(ctor, "msg_bar_forward", [f = a.msg_bar_forward](ui::Event& ev) {
          if (const std::optional<ContextMenuRequest> message = MessageBarRequest(ev)) {
            Run(f, *message);
          }
        });
        At(ctor, "msg_bar_react", [f = a.msg_bar_react](ui::Event& ev) {
          if (const std::optional<ContextMenuRequest> message = MessageBarRequest(ev)) {
            Run(f, *message);
          }
        });
        At(ctor, "msg_bar_more", [f = a.msg_bar_more](ui::Event& ev) {
          if (const std::optional<ContextMenuRequest> message = MessageBarRequest(ev)) {
            Run(f, *message);
          }
        });
        Bind<std::string>(ctor, "call_back", a.call_back);
        Bind(ctor, "join_group_call", a.join_group_call);
        Bind(ctor, "stranger_add", a.stranger_add);
        Bind(ctor, "stranger_block", a.stranger_block);
        Bind(ctor, "open_group_members", a.open_group_members);
        At(ctor, "open_peer_sheet", [f = a.open_peer_sheet](ui::Event& ev) { Run(f, MenuPositionBelowEvent(ev)); });
        Bind(ctor, "sync_with_peer", a.sync_with_peer);
        Bind(ctor, "retry_gap_sync", a.retry_gap_sync);
        Bind(ctor, "continue_without_missing", a.continue_without_missing);
        Bind(ctor, "start_new_secure_chat", a.start_new_secure_chat);
        Bind(ctor, "pause_integrity_only", a.pause_integrity_only);
        Bind(ctor, "copy_psk_key", a.copy_psk_key);
        Bind(ctor, "toggle_psk_import", a.toggle_psk_import);
        Bind(ctor, "import_psk", a.import_psk);
        Bind(ctor, "verify_psk", a.verify_psk);
        Bind(ctor, "rotate_psk_export", a.rotate_psk_export);
        Bind(ctor, "load_older_history", a.load_older_history);
        Bind(ctor, "retry_peer_dial", a.retry_peer_dial);
        Bind(ctor, "messages_scroll", a.messages_scroll);
        Bind(ctor, "jump_to_latest", a.jump_to_latest);
        BindAnswerEvents(ctor, answers);
      });
}

bool RegisterChatShellModel(ui::Context* context, ChatShellState& state, ChatShellActions actions,
                            ChatAnswerActions answers, HomeEditDrag& home_edit) {
  return DataModelHost::Instance().Register(
      context, "shell",
      [&state, a = std::move(actions), answers = std::move(answers), &home_edit](ui::DataModelConstructor& ctor) {
        BindChatShellState(ctor, state);
        Bind(ctor, "sessions_search_changed", a.sessions_search_changed);
        // A change event runs before data-value copies the field into the model: the new text is taken from the event.
        At(ctor, "ai_sessions_search_changed", [f = a.ai_sessions_search, &state](ui::Event& ev) {
          state.ai_sessions_query = ev.GetParameter<ui::String>("value", state.ai_sessions_query);
          Run(f);
          if (ev.GetParameter<bool>("linebreak", false)) {
            DismissKeyboard(ev);
          }
        });
        At(ctor, "ai_sessions_search", [f = a.ai_sessions_search](ui::Event& ev) {
          Run(f);
          DismissKeyboard(ev);
        });
        Bind(ctor, "toggle_archived", a.toggle_archived);
        Bind(ctor, "reconnect_account", a.reconnect_account);
        Bind(ctor, "toggle_archived_ai", a.toggle_archived_ai);
        Bind(ctor, "sessions_scroll", a.sessions_scroll);
        Bind(ctor, "ai_sessions_scroll", a.ai_sessions_scroll);
        Bind(ctor, "sessions_load_more", a.sessions_load_more);
        Bind(ctor, "new_chat", a.new_chat);
        Bind(ctor, "empty_add_contact", a.empty_add_contact);
        At(ctor, "open_new_session_menu",
           [f = a.open_new_session_menu](ui::Event& ev) { Run(f, MenuPositionBelowEvent(ev)); });
        Bind<std::string>(ctor, "select_thread", a.select_thread);
        Bind<int>(ctor, "home_open_brief", a.home_open_brief);
        Bind(ctor, "home_brief_all", a.home_brief_all);
        Bind(ctor, "home_open_new_people", a.home_open_new_people);
        Bind(ctor, "home_open_security", a.home_open_security);
        Bind(ctor, "recovery_reminder_open", a.recovery_reminder_open);
        Bind(ctor, "recovery_reminder_later", a.recovery_reminder_later);
        Bind(ctor, "device_removed_relink", a.device_removed_relink);
        Bind(ctor, "device_removed_ok", a.device_removed_ok);
        Bind(ctor, "update_card_open", a.update_card_open);
        Bind(ctor, "update_card_later", a.update_card_later);
        Bind<int>(ctor, "home_open_favorite", a.home_open_favorite);
        Bind(ctor, "home_open_calls", a.home_open_calls);
        Bind(ctor, "home_open_chats", a.home_open_chats);
        Bind(ctor, "home_open_mentions", a.home_open_mentions);
        Bind(ctor, "home_edit_open", a.home_edit_open);
        Bind<std::string>(ctor, "home_widget_remove", a.home_widget_remove);
        Bind<std::string>(ctor, "home_widget_add", a.home_widget_add);
        Bind<std::string>(ctor, "home_edit_drag_start",
                          [f = a.home_edit_drag_start, &home_edit](const std::string& id) {
                            home_edit.Start();
                            Run(f, id);
                          });
        At(ctor, "home_edit_drag", [held = a.home_edit_held_slot, move = a.home_edit_move, &home_edit](ui::Event& ev) {
          const std::optional<size_t> from = held ? held() : std::nullopt;
          if (!from) {
            return;
          }
          if (const std::optional<size_t> to = home_edit.Nearest(ev, *from)) {
            if (*to != *from) {
              Run(move, *to);
            }
            home_edit.Follow(*from, *to);
          }
        });
        Bind(ctor, "home_edit_drag_end", [held = a.home_edit_held_slot, f = a.home_edit_drag_end, &home_edit] {
          home_edit.End(held ? held() : std::nullopt);
          Run(f);
        });
        BindAnswerEvents(ctor, answers);
      });
}

} // namespace pp::dude::view
