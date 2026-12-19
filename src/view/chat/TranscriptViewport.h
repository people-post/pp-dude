#pragma once

#include <optional>
#include <string>

namespace ui {
class Context;
class Element;
} // namespace ui

namespace pp::dude::view {

class TranscriptViewport;

/** The chat transcript's scroll box (`chat-messages`) as it is now: read and moved by the transcript's scroller. */
class TranscriptScrollBox {
public:
  explicit TranscriptScrollBox(ui::Element* element) : el_(element) {}

  float GetScrollTop() const;
  float GetScrollHeight() const;
  float GetClientHeight() const;
  /** Shown (a full-screen call page hides the chat: then nothing in it is laid out, and every reading is 0). */
  bool IsVisible() const;
  /** Moves it at once; the scroll event this raises arrives before the call returns. */
  void SetScrollTop(float top) const;
  /** With a pointer (`input--pointer` on the shell's root, any layout): its rows have a hover bar to hide while
   *  scrolling. */
  bool HasHoverBar() const;
  /** The `messages--scrolling` class, which hides the hover bar. */
  void SetScrolling(bool scrolling) const;

private:
  friend class TranscriptViewport;
  ui::Element* el_;
};

/**
 * The transcript in the chat document (rows carry `message-id`). Holds the screen's context by reference: it may
 * change (a remount, a new window) and be null (headless). UI thread.
 */
class TranscriptViewport {
public:
  explicit TranscriptViewport(ui::Context*& context) : context_(context) {}

  /** The chat document is there. */
  bool HasDocument() const;
  /** The scroll box, when it is mounted. */
  std::optional<TranscriptScrollBox> Box() const;
  /** Row `message_id` is mounted. */
  bool HasRow(const std::string& message_id) const;
  /**
   * Where row `message_id` sits in `box`'s content, whatever the scroll offset: from the box's top edge, plus the
   * offset. None when it is not mounted.
   */
  std::optional<float> RowContentOffset(const TranscriptScrollBox& box, const std::string& message_id) const;
  /** The tint on the row a jump landed on (`message-row-jump-target`); nothing when the row is not mounted. */
  void MarkJumpTarget(const std::string& message_id, bool on) const;
  /** Scrolls row `message_id` to the top of the view; the scroll event arrives before the call returns. */
  void ScrollRowIntoView(const std::string& message_id) const;
  /** An idle screen draws no frames: wakes it once more after `seconds`. */
  void RequestUpdateIn(double seconds) const;

private:
  ui::Element* Row(const std::string& message_id) const;

  ui::Context*& context_;
};

} // namespace pp::dude::view
