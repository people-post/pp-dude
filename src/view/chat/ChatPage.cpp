#include "view/chat/ChatPage.h"

#include "common/runtime/AppRuntime.h"

#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/style/Property.h>

#include <algorithm>
#include <cmath>

namespace pp::dude::view {

namespace {

/** Sets `name` to `dp` unless it already is (no relayout for an unchanged value). Returns whether it changed. */
bool SetDpIfChanged(ui::Element* element, const char* name, const float dp) {
  if (!element) {
    return false;
  }
  if (const ui::Property* now = element->GetLocalProperty(name)) {
    const ui::NumericValue value = now->GetNumericValue();
    if (value.unit == ui::Unit::DP && std::abs(value.number - dp) < 0.5f) {
      return false;
    }
  }
  element->SetProperty(name, std::to_string(static_cast<int>(std::lround(dp))) + "dp");
  return true;
}

ui::Element* FirstByClass(ui::Element* root, const char* name) {
  ui::ElementList found;
  root->GetElementsByClassName(found, name);
  return found.empty() ? nullptr : found.front();
}

std::optional<ListScroll> ScrollOf(ui::Element* el) {
  if (!el) {
    return std::nullopt;
  }
  return ListScroll{.top = el->GetScrollTop(), .height = el->GetScrollHeight(), .client = el->GetClientHeight()};
}

} // namespace

void KeepClearOfComposer(ui::Element* overlay, const char* mount_id) {
  // A phone chat's composer is a clear bar with a floating pill over the transcript (TODO #202), which runs down under it: the
  // transcript's end spacer, its fade and the "new messages" pill follow the bar's height (one line or five, a
  // picture chip, a quote, the home indicator or the keyboard), so the newest message and the pill stay above it.
  // The wide layout's frosted composer strip does the same over its column.
  ui::Element* mount = overlay ? overlay->GetElementById(mount_id) : nullptr;
  ui::Context* context = mount ? mount->GetContext() : nullptr;
  if (!context) {
    return;
  }
  const float ratio =
      context->GetDensityIndependentPixelRatio() > 0.f ? context->GetDensityIndependentPixelRatio() : 1.f;
  float bar_dp = mount->GetOffsetHeight() / ratio;
  if (bar_dp <= 0.f) {
    return;
  }
  float clear_dp = bar_dp + kComposerClearGapDp;
  // The wide layout's composer is a floating panel (its material, inset in the strip): the spacer is measured from the
  // panel's top edge to where the transcript's visible area ends, not taken from the mount's height, so it holds
  // whatever the column, the transcript and the strip's margins add up to; the newest message rests above the panel.
  ui::Element* panel = overlay->QuerySelector(".shell-pane-composer-bar > .bar-material");
  ui::Element* messages = FirstByClass(overlay, "messages");
  if (panel && panel->GetOffsetHeight() > 0.f) {
    const float panel_top = panel->GetAbsoluteOffset(ui::BoxArea::Border).y;
    bar_dp = (overlay->GetAbsoluteOffset(ui::BoxArea::Border).y + overlay->GetBox().GetSize(ui::BoxArea::Border).y -
              panel_top) /
             ratio;
    if (messages && messages->GetClientHeight() > 0.f) {
      const float messages_bottom = messages->GetAbsoluteOffset(ui::BoxArea::Padding).y + messages->GetClientHeight();
      clear_dp = (messages_bottom - panel_top) / ratio + kComposerClearGapDp;
    } else {
      clear_dp = bar_dp + kComposerClearGapDp;
    }
  }
  bool changed = SetDpIfChanged(FirstByClass(overlay, "composer-clear"), "height", clear_dp);
  changed |= SetDpIfChanged(FirstByClass(overlay, "chat-composer-fade"), "bottom", bar_dp);
  changed |= SetDpIfChanged(FirstByClass(overlay, "chat-jump-latest"), "bottom", bar_dp + kJumpLatestGapDp);
  if (changed) {
    // This runs after the frame's layout, and the frame is drawn right after it: the new spacer would be laid out (and the
    // transcript kept at its bottom) only in the next frame, which an idle window never runs, leaving the newest messages
    // under the panel (or a gap above it) until the next event. Ask for that frame; with nothing changed it asks for none.
    AppRuntime::PostUI([]() {});
  }
}

bool FocusIs(ui::Context* context, const char* id) {
  ui::Element* focus = context ? context->GetFocusElement() : nullptr;
  return focus && focus->GetId() == id;
}

ui::Element* ChatMenuAnchor(ui::Element* target) {
  for (ui::Element* cur = target; cur; cur = cur->GetParentNode()) {
    if (cur->HasAttribute("message-id") || cur->HasAttribute("share-text")) {
      return cur;
    }
  }
  return nullptr;
}

bool ChatPage::HasDocument() const {
  return context_ && context_->GetNumDocuments() > 0;
}

ui::ElementDocument* ChatPage::Document() const {
  return HasDocument() ? context_->GetDocument(0) : nullptr;
}

ElementLookup ChatPage::Lookup() const {
  return [this](const std::string& element_id) -> ui::Element* {
    ui::ElementDocument* document = Document();
    return document ? document->GetElementById(element_id) : nullptr;
  };
}

float ChatPage::DpRatio() const {
  const float ratio = context_ ? context_->GetDensityIndependentPixelRatio() : 1.f;
  return ratio > 0.f ? ratio : 1.f;
}

float ChatPage::WidthDp(const float unknown_dp) const {
  return context_ ? static_cast<float>(context_->GetDimensions().x) / DpRatio() : unknown_dp;
}

void ChatPage::RequestUpdate() const {
  if (context_) {
    context_->RequestNextUpdate(0.0);
  }
}

std::optional<ListScroll> ChatPage::SessionListScroll() const {
  ui::ElementDocument* document = Document();
  return document ? ScrollOf(document->GetElementById("sidebar-sessions")) : std::nullopt;
}

std::optional<ListScroll> ChatPage::AiSessionListScroll() const {
  ui::ElementDocument* document = Document();
  if (!document) {
    return std::nullopt;
  }
  for (const char* id : {"ai-drawer-sessions", "ai-list-sessions", "home-ai-sessions"}) {
    if (ui::Element* el = document->GetElementById(id); el && el->GetClientHeight() > 0.5f) {
      return ScrollOf(el); // the one laid out (the desktop list stays in the DOM, hidden, on a phone)
    }
  }
  return std::nullopt;
}

void ChatPage::Focus(const char* id) const {
  if (ui::ElementDocument* document = Document()) {
    if (ui::Element* el = document->GetElementById(id)) {
      el->Focus();
    }
  }
}

bool ChatPage::CycleFocus(const char* selector, const bool backwards) const {
  ui::ElementDocument* document = Document();
  if (!document) {
    return false;
  }
  ui::ElementList found;
  document->QuerySelectorAll(found, selector);
  std::vector<ui::Element*> buttons;
  for (ui::Element* button : found) {
    if (button->IsVisible(true)) {
      buttons.push_back(button);
    }
  }
  if (buttons.empty()) {
    return false;
  }
  size_t at = buttons.size(); // none of them has the focus
  for (ui::Element* focus = context_->GetFocusElement(); focus && at == buttons.size();
       focus = focus->GetParentNode()) {
    const auto it = std::find(buttons.begin(), buttons.end(), focus);
    if (it != buttons.end()) {
      at = static_cast<size_t>(it - buttons.begin());
    }
  }
  size_t next = 0;
  if (at == buttons.size()) {
    next = backwards ? buttons.size() - 1 : 0;
  } else {
    next = backwards ? (at + buttons.size() - 1) % buttons.size() : (at + 1) % buttons.size();
  }
  buttons[next]->Focus();
  return true;
}

std::optional<std::vector<std::string>> ChatPage::PicturesOnScreen() const {
  ui::ElementDocument* document = Document();
  ui::Element* scroll = document ? document->GetElementById("chat-messages") : nullptr;
  if (!scroll || scroll->GetClientHeight() <= 0.f) {
    return std::nullopt;
  }
  const float top = scroll->GetAbsoluteOffset(ui::BoxArea::Padding).y;
  const float bottom = top + scroll->GetClientHeight();
  ui::ElementList placeholders;
  document->GetElementsByClassName(placeholders, "chat-picture-placeholder");
  std::vector<std::string> on_screen;
  for (ui::Element* element : placeholders) {
    const float y = element->GetAbsoluteOffset(ui::BoxArea::Border).y;
    const float h = element->GetBox().GetSize(ui::BoxArea::Border).y;
    if (y < bottom && y + h > top) {
      on_screen.push_back(element->GetAttribute<ui::String>("pic-hash", ""));
    }
  }
  return on_screen;
}

float ChatPage::OverlayTopDp() const {
  ui::ElementDocument* document = Document();
  ui::Element* overlay = document ? document->GetElementById("shell-chat-overlay") : nullptr;
  return overlay ? overlay->GetAbsoluteOffset(ui::BoxArea::Border).y / DpRatio() : 0.f;
}

float ChatPage::HeaderBottomDp() const {
  ui::ElementDocument* document = Document();
  // The phone chat's header is the stack bar's (projects/nav-stacks NV001), over the overlay.
  ui::Element* overlay = document ? document->GetElementById("shell-chat-overlay") : nullptr;
  ui::Element* header = overlay ? document->GetElementById("shell-stack-bar") : nullptr;
  if (!header) {
    return 0.f;
  }
  return (header->GetAbsoluteOffset(ui::BoxArea::Border).y + header->GetBox().GetSize(ui::BoxArea::Border).y) /
         DpRatio();
}

void ChatPage::KeepComposerClear() const {
  ui::ElementDocument* document = Document();
  if (!document) {
    return;
  }
  if (ui::Element* overlay = document->GetElementById("shell-chat-overlay")) {
    KeepClearOfComposer(overlay);
  } else if (ui::Element* pane = document->GetElementById("pane-chat")) {
    // The wide layout: the composer strip floats over the conversation column's end (wide.rcss).
    KeepClearOfComposer(pane, "pane-composer-chat");
  }
}

} // namespace pp::dude::view
