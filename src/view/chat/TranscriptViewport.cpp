#include "view/chat/TranscriptViewport.h"

#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>

namespace pp::dude::view {

float TranscriptScrollBox::GetScrollTop() const {
  return el_->GetScrollTop();
}

float TranscriptScrollBox::GetScrollHeight() const {
  return el_->GetScrollHeight();
}

float TranscriptScrollBox::GetClientHeight() const {
  return el_->GetClientHeight();
}

bool TranscriptScrollBox::IsVisible() const {
  return el_->IsVisible(true);
}

void TranscriptScrollBox::SetScrollTop(const float top) const {
  el_->SetScrollTop(top);
}

bool TranscriptScrollBox::InWideLayout() const {
  for (ui::Element* up = el_; up != nullptr; up = up->GetParentNode()) {
    if (up->IsClassSet("shell-body--rail")) {
      return true;
    }
  }
  return false;
}

void TranscriptScrollBox::SetScrolling(const bool scrolling) const {
  el_->SetClass("messages--scrolling", scrolling);
}

bool TranscriptViewport::HasDocument() const {
  return context_ && context_->GetNumDocuments() > 0;
}

std::optional<TranscriptScrollBox> TranscriptViewport::Box() const {
  if (!HasDocument()) {
    return std::nullopt;
  }
  ui::Element* el = context_->GetDocument(0)->GetElementById("chat-messages");
  if (!el) {
    return std::nullopt;
  }
  return TranscriptScrollBox(el);
}

ui::Element* TranscriptViewport::Row(const std::string& message_id) const {
  if (message_id.empty() || !HasDocument()) {
    return nullptr;
  }
  return context_->GetDocument(0)->QuerySelector(("[message-id=\"" + message_id + "\"]").c_str());
}

bool TranscriptViewport::HasRow(const std::string& message_id) const {
  return Row(message_id) != nullptr;
}

std::optional<float> TranscriptViewport::RowContentOffset(const TranscriptScrollBox& box,
                                                          const std::string& message_id) const {
  ui::Element* row = Row(message_id);
  if (!row) {
    return std::nullopt;
  }
  return row->GetAbsoluteOffset(ui::BoxArea::Border).y - box.el_->GetAbsoluteOffset(ui::BoxArea::Border).y +
         box.GetScrollTop();
}

void TranscriptViewport::MarkJumpTarget(const std::string& message_id, const bool on) const {
  if (ui::Element* row = Row(message_id)) {
    row->SetClass("message-row-jump-target", on);
  }
}

void TranscriptViewport::ScrollRowIntoView(const std::string& message_id) const {
  if (ui::Element* row = Row(message_id)) {
    row->ScrollIntoView(true);
  }
}

void TranscriptViewport::RequestUpdateIn(const double seconds) const {
  if (context_) {
    context_->RequestNextUpdate(seconds);
  }
}

} // namespace pp::dude::view
