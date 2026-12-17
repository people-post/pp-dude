#pragma once

#include <ui/base/Types.h>

#include <cstddef>
#include <optional>
#include <string>

namespace ui {
class Context;
}

namespace pp::dude::view {

/**
 * The composer's input (`draft-input` in the chat document), read and written for whoever edits the draft from
 * outside the document (the `@` picker). Holds the screen's context by reference: it may change (a new window) and
 * be null (headless). Every call does nothing, or returns none, while the input is not there. UI thread.
 */
class DraftInput {
public:
  explicit DraftInput(ui::Context*& context) : context_(context) {}

  /** The text as the input holds it now. */
  std::optional<std::string> Text() const;
  /** The caret in `text` (the input's text) as a byte offset; the input counts code points. */
  std::optional<size_t> CaretByte(const std::string& text) const;
  /** Where a menu opens just above the input, at its left edge. */
  std::optional<ui::Vector2i> MenuAnchorAbove() const;
  /** Sets the input's text, focuses it and puts the caret at byte `caret_byte`. */
  void Put(const std::string& text, size_t caret_byte) const;
  /** Sets the input's text (no focus, the caret where the input puts it); false when there is no input. */
  bool SetText(const std::string& text) const;
  /** The caret to the end of the text, without the focus (no on-screen keyboard). */
  void CaretToEnd() const;
  /** Focuses the input; FocusAtEnd also puts the caret at the end of its text. */
  void Focus() const;
  void FocusAtEnd() const;
  /** The input lets go of the focus (the on-screen keyboard goes with it). */
  void Blur() const;
  /** Whether the input has the keyboard focus. */
  bool Focused() const;

private:
  ui::Context*& context_;
};

} // namespace pp::dude::view
