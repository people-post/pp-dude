#pragma once

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** A text field other than the chat's composer that the emoji picker types into (the ask-AI panel's input). */
struct EmojiField {
  /** The field's element id: a press in it, or the emoji key again, brings the on-screen keyboard back to it. */
  std::string id;
  /** Adds the emoji picked at the field's end. */
  std::function<void(const std::string& emoji)> insert;
  /** The phone's emoji keyboard's delete key: the field's last character goes. */
  std::function<void()> erase_last;
};

/**
 * Emoji-picker open hooks for ChatController (no EmojiPicker::Instance()).
 * Application fills from EmojiPicker. Clear via BindEmojiPickerNotify({}).
 */
struct EmojiPickerNotifyPorts {
  std::function<void()> open_insert;
  /** The same picker for another field (the ask-AI panel's input). */
  std::function<void(EmojiField field)> open_insert_into;
  std::function<void(const std::string& message_id)> open_react;
  /** Closes the picker when it is open (search inside a chat takes the composer's place). */
  std::function<void()> close_if_open;
};

} // namespace pp::dude::present
