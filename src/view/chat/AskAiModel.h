#pragma once

#include "view/ContextMenuHost.h"

#include <ui/base/Types.h>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
class Element;
} // namespace ui

namespace pp::dude::view {

/** One bubble in the panel, drawn like the chat's. */
struct AskAiRow {
  ui::String id;
  bool user = false;
  ui::String content_rml;
};

/** What the panel binds ("ask_ai" data model). */
struct AskAiView {
  /** The PP 客服 chat shows (a settings "?", DEV/PLAN-help-to-support-panel.md): no AI anywhere in the sheet. */
  bool support = false;
  /** PP 客服 mode: the question waits for its reply ("replying…"), or has waited 90 s ("got it, it comes here"). */
  bool support_waiting = false;
  bool support_slow = false;
  /** PP 客服 mode: why nothing can be sent yet (getting ready, not ready, unavailable); "" when it can. */
  ui::String support_note;
  /** The mode's own words (the controller picks them): the header button's title, the privacy line, the input's label. */
  ui::String open_chat_title;
  ui::String privacy_text;
  ui::String placeholder_text;
  /** The first-time privacy card, until "Got it". */
  bool show_intro = false;
  std::vector<AskAiRow> rows;
  bool thinking = false;
  /** The question waiting for a free turn ("" when none). */
  ui::String queued_text;
  /** The AI could not answer: one plain sentence, and the "Ask PP Support" button. */
  bool error = false;
  bool show_support = false;
  /** The unsent text of the mode shown; kept when the panel closes. */
  ui::String draft;
  /** Camera and attachment buttons (the shared AI conversation only). */
  bool show_media = true;
  /** The picture waiting for its question (being prepared, or ready with its thumbnail). */
  bool has_picture = false;
  bool picture_preparing = false;
  ui::String picture_src;
};

/** The panel's buttons, and the answers' own buttons and links (their markup is the chat's). */
struct AskAiActions {
  /** The bold plus: the items of its floating card (Camera, Photos, File); none: no card. */
  std::function<std::vector<ContextMenuAction>()> attach_menu;
  std::function<void()> emoji;
  std::function<void()> remove_picture;
  std::function<void()> send;
  std::function<void()> intro_seen;
  std::function<void()> support;
  std::function<void()> own_ai_help;
  std::function<void()> open_in_chat;
  std::function<void(const std::string& entry_id, int action_index)> run_action;
  std::function<void(const std::string& entry_id, int link_index)> open_link;
};

/** What a bubble shows, as plain text: no markup, one line per block. `row` is the bubble's row element. */
std::string AskAiBubblePlainText(ui::Element* row);

/**
 * The words a long press / right click on a panel bubble copies: the text selection if there is one, else the
 * bubble's text. None for a press outside the bubbles.
 */
std::optional<std::string> AskAiBubbleText(const ContextMenuRequest& request);

/** The "ask_ai" data model: the ask-AI sheet (or the wide layout's side panel). UI thread. */
class AskAiModel {
public:
  explicit AskAiModel(AskAiActions actions) : actions_(std::move(actions)) {}

  bool Register(ui::Context* context);
  AskAiView& state() { return view_; }
  const AskAiView& state() const { return view_; }
  void Dirty(const char* field);
  void DirtyAll();
  /** The input shows `text` now, the caret at its end (the model copies the draft on its next update). */
  void ShowInputText(const std::string& text);
  /**
   * Per frame while the panel is open: the scroll's end spacer is kept as tall as the floating input bar, and while
   * `scroll_frames` is above 0 the newest bubble is scrolled into view (one frame used each time).
   */
  void Tick(int& scroll_frames);

private:
  void SyncComposerClear(int& scroll_frames);

  AskAiActions actions_;
  ui::Context* context_ = nullptr;
  AskAiView view_;
};

} // namespace pp::dude::view
