#pragma once

#include "view/chat/VoiceBubbleDom.h"

#include <optional>
#include <string>
#include <vector>

namespace ui {
class Context;
class Element;
class ElementDocument;
} // namespace ui

namespace pp::dude::view {

/** How far a list is scrolled, px: its scroll offset, its content's height and its visible height. */
struct ListScroll {
  float top = 0.f;
  float height = 0.f;
  float client = 0.f;
};

/** Between the newest message and the composer bar; between the "new messages" pill and the bar. */
inline constexpr float kComposerClearGapDp = 12.f;
inline constexpr float kJumpLatestGapDp = 16.f;

/**
 * Keeps `overlay`'s transcript end spacer, fade and "new messages" pill clear of its floating composer bar (the element
 * `mount_id` inside it), whatever the bar's height: the phone's #shell-chat-overlay, or the wide layout's conversation
 * column (#pane-chat, mount #pane-composer-chat). Per frame; changes nothing when they already are.
 */
void KeepClearOfComposer(ui::Element* overlay, const char* mount_id = "shell-composer-mount");

/** Whether the element with the keyboard focus in `context` has the id `id`. */
bool FocusIs(ui::Context* context, const char* id);

/** The message row (or shared text) a long press on `target` is about: the menu's anchor; none outside them. */
ui::Element* ChatMenuAnchor(ui::Element* target);

/**
 * The chat screen's page, as its controller reads and moves it: the document, its size, its lists, its focus. `context`
 * is the controller's (none before Setup). UI thread.
 */
class ChatPage {
public:
  explicit ChatPage(ui::Context*& context) : context_(context) {}

  bool HasDocument() const;
  /** The page's document, for the view's drawing helpers (none before Setup). */
  ui::ElementDocument* Document() const;
  /** Finds an element of the page by its id. */
  ElementLookup Lookup() const;
  /** Pixels per dp (1 when unknown), and the window's width in dp (`unknown_dp` before Setup). */
  float DpRatio() const;
  float WidthDp(float unknown_dp) const;
  /** Asks for the page's next update at once (an idle window runs one). */
  void RequestUpdate() const;

  /** The chats list's scroll (#sidebar-sessions); the AI chats list laid out now (the drawer, the list or Home's). */
  std::optional<ListScroll> SessionListScroll() const;
  std::optional<ListScroll> AiSessionListScroll() const;

  /** Moves the focus to the element `id` (nothing when there is none). */
  void Focus(const char* id) const;
  /**
   * Tab inside a modal panel: the focus goes to the next (or previous) visible element matching `selector`, round;
   * false when none matches.
   */
  bool CycleFocus(const char* selector, bool backwards) const;

  /** The `pic-hash` of each picture placeholder in the transcript's visible area; none when it is not laid out. */
  std::optional<std::vector<std::string>> PicturesOnScreen() const;

  /** The phone's chat overlay's top, and its header's lower edge, in dp (0 when not shown). */
  float OverlayTopDp() const;
  float HeaderBottomDp() const;
  /** KeepClearOfComposer on the chat shown: the phone's overlay, else the wide layout's column. */
  void KeepComposerClear() const;

private:
  ui::Context*& context_;
};

} // namespace pp::dude::view
