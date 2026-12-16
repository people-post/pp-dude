#pragma once

#include "view/chat/ChatActions.h"
#include "view/chat/ChatScreenState.h"
#include "view/chat/HomeEditDrag.h"
#include "view/chat/VoiceBubbleDom.h"
#include "view/chat/VoicePressFollow.h"

namespace ui {
class Context;
} // namespace ui

namespace pp::dude::view {

/**
 * Registers the "chat" data model on `context`: `state`'s fields, and the page's events, which run `actions` and
 * `answers`. The microphone's press arms `voice_follow`; a press on a sound's bar starts `seek_drag`. UI thread; the
 * references outlive the model.
 */
bool RegisterChatModel(ui::Context* context, ChatScreenState& state, ChatActions actions, ChatAnswerActions answers,
                       VoicePressFollow& voice_follow, VoiceSeekDrag& seek_drag);

/** The same for the "shell" model's chat parts: the chats lists, Home and its edit page (`home_edit` moves its rows). */
bool RegisterChatShellModel(ui::Context* context, ChatShellState& state, ChatShellActions actions,
                            ChatAnswerActions answers, HomeEditDrag& home_edit);

} // namespace pp::dude::view
