#include "view/shell/ShellNavBarScroll.h"

#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

#include <algorithm>
#include <utility>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

constexpr const char* kChatOverlayId = "shell-chat-overlay";
constexpr const char* kTranscriptId = "chat-messages";
constexpr const char* kChatHiddenClass = "chat-bar-hidden";
constexpr const char* kPageScrollClass = "nav-bar-scroll";
constexpr const char* kStackBarId = "shell-stack-bar";
constexpr const char* kStackBarScrolledClass = "shell-stack-bar--scrolled";
constexpr const char* kStackBarHiddenClass = "shell-stack-bar--hidden";

float DpRatio(ui::Element* element) {
  ui::Context* context = element ? element->GetContext() : nullptr;
  const float ratio = context ? context->GetDensityIndependentPixelRatio() : 1.f;
  return ratio > 0.f ? ratio : 1.f;
}

/** How far `scroller` is from its top or (`from_bottom`) its bottom, in dp; a rubber band past either end counts as
 *  the end (its spring back is no move). */
float FromHomeDp(ui::Element* scroller, const bool from_bottom) {
  const float max_top = std::max(0.f, scroller->GetScrollHeight() - scroller->GetClientHeight());
  const float top = std::clamp(scroller->GetScrollTop(), 0.f, max_top);
  return (from_bottom ? max_top - top : top) / DpRatio(scroller);
}

void SetClassIfChanged(ui::Element* element, const char* name, const bool on) {
  if (element->IsClassSet(name) != on) {
    element->SetClass(name, on);
  }
}

} // namespace

void ShellNavBarScroll::Attach(ui::ElementDocument* document) {
  Detach();
  if (!document) {
    return;
  }
  document_ = document->GetObserverPtr();
  document->AddEventListener(ui::EventId::Scroll, this);
  Refresh();
}

void ShellNavBarScroll::Detach() {
  if (document_) {
    document_->RemoveEventListener(ui::EventId::Scroll, this);
  }
  document_ = nullptr;
  overlay_ = nullptr;
}

void ShellNavBarScroll::Refresh() {
  if (!document_) {
    return;
  }
  ui::Element* overlay = document_->GetElementById(kChatOverlayId);
  overlay_ = overlay ? overlay->GetObserverPtr() : ui::ObserverPtr<ui::Element>{};
  // A remount (a sheet opening over the chat) rebuilds the transcript, whose scroll position comes back only later:
  // keep the state it had and let the next scroll decide. A chat that closed starts the next one with its bar shown.
  if (!overlay) {
    chat_.Reset();
  }
  ui::Element* scroller = top_ == Top::Page ? PageScroller() : nullptr;
  page_scrolled_ = scroller && NavBarCollapseModel::ContentUnderBar(FromHomeDp(scroller, false));
  Apply();
}

void ShellNavBarScroll::ShowTop(const Top top, std::string page_host_id) {
  top_ = top;
  page_host_id_ = top == Top::Page ? std::move(page_host_id) : std::string();
  // A page that comes on top shows the bar; it counts its next scroll from the top (a quick first move already lands
  // well down the page). A chat keeps its own state: one read away from its newest messages keeps its header hidden.
  page_.Reset();
  Refresh();
}

void ShellNavBarScroll::SetFirstPageScrolled(const bool scrolled) {
  if (first_scrolled_ == scrolled) {
    return;
  }
  first_scrolled_ = scrolled;
  if (top_ == Top::FirstPage) {
    Apply();
  }
}

void ShellNavBarScroll::Apply() {
  if (!document_) {
    return;
  }
  bool scrolled = false;
  bool hidden = false;
  switch (top_) {
    case Top::FirstPage:
      scrolled = first_scrolled_;
      break;
    case Top::Chat:
      scrolled = true;
      hidden = chat_.hidden;
      break;
    case Top::Page:
      scrolled = page_scrolled_;
      hidden = page_.hidden;
      break;
  }
  if (ui::Element* bar = document_->GetElementById(kStackBarId)) {
    SetClassIfChanged(bar, kStackBarScrolledClass, scrolled);
    SetClassIfChanged(bar, kStackBarHiddenClass, hidden);
  }
  if (ui::Element* overlay = overlay_.get()) {
    SetClassIfChanged(overlay, kChatHiddenClass, top_ == Top::Chat && chat_.hidden);
  }
}

void ShellNavBarScroll::ProcessEvent(ui::Event& event) {
  ui::Element* target = event.GetTargetElement();
  if (!target) {
    return;
  }
  if (top_ == Top::Chat && target->GetId() == kTranscriptId) {
    OnChatScroll(target);
  } else if (top_ == Top::Page && target->IsClassSet(kPageScrollClass) && InPageHost(target)) {
    OnPageScroll(target);
  }
}

ui::Element* ShellNavBarScroll::PageScroller() const {
  ui::Element* host = document_ && !page_host_id_.empty() ? document_->GetElementById(page_host_id_) : nullptr;
  if (!host) {
    return nullptr;
  }
  ui::ElementList scrollers;
  host->GetElementsByClassName(scrollers, kPageScrollClass);
  return scrollers.empty() ? nullptr : scrollers.front();
}

bool ShellNavBarScroll::InPageHost(ui::Element* scroller) const {
  // Only the top page scrolls; a page under it (shown during a swipe back) does not set the bar.
  for (ui::Element* node = scroller->GetParentNode(); node; node = node->GetParentNode()) {
    if (node->GetId() == page_host_id_) {
      return true;
    }
  }
  return false;
}

void ShellNavBarScroll::OnPageScroll(ui::Element* scroller) {
  const float from_top_dp = FromHomeDp(scroller, false);
  const bool scrolled = NavBarCollapseModel::ContentUnderBar(from_top_dp);
  const bool flipped = page_.OnScroll(from_top_dp);
  if (scrolled != page_scrolled_ || flipped) {
    page_scrolled_ = scrolled;
    Apply();
  }
}

void ShellNavBarScroll::OnChatScroll(ui::Element* transcript) {
  // Only the phone's chat page has the overlay (found once per remount); the desktop transcript keeps its header.
  if (!overlay_) {
    return;
  }
  // The chat's search field is in the bar: while it is open the bar stays (a search steps through the history).
  ui::Element* panel = transcript->GetParentNode();
  while (panel && !panel->IsClassSet("chat-panel")) {
    panel = panel->GetParentNode();
  }
  if (panel && panel->IsClassSet("chat-panel--searching")) {
    const bool was_hidden = chat_.hidden;
    chat_.Reset();
    if (was_hidden) {
      Apply();
    }
    return;
  }
  if (chat_.OnScroll(FromHomeDp(transcript, true))) {
    Apply();
  }
}

} // namespace pp::dude::view
