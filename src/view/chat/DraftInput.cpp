#include "view/chat/DraftInput.h"

#include <ui/base/StringUtilities.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/widgets/ElementFormControlTextArea.h>

namespace pp::dude::view {

namespace {

ui::ElementFormControlTextArea* Find(ui::Context* context) {
  if (!context || context->GetNumDocuments() == 0) {
    return nullptr;
  }
  return ui_dynamic_cast<ui::ElementFormControlTextArea*>(context->GetDocument(0)->GetElementById("draft-input"));
}

} // namespace

std::optional<std::string> DraftInput::Text() const {
  if (ui::ElementFormControlTextArea* draft = Find(context_)) {
    return std::string(draft->GetValue().c_str());
  }
  return std::nullopt;
}

std::optional<size_t> DraftInput::CaretByte(const std::string& text) const {
  ui::ElementFormControlTextArea* draft = Find(context_);
  if (!draft) {
    return std::nullopt;
  }
  int start = 0;
  int end = 0;
  draft->GetSelection(&start, &end, nullptr);
  // The input counts code points; the text is UTF-8 bytes (a Chinese draft).
  return static_cast<size_t>(ui::StringUtilities::ConvertCharacterOffsetToByteOffset(text, end));
}

std::optional<ui::Vector2i> DraftInput::MenuAnchorAbove() const {
  ui::ElementFormControlTextArea* draft = Find(context_);
  if (!draft) {
    return std::nullopt;
  }
  const ui::Vector2f offset = draft->GetAbsoluteOffset(ui::BoxArea::Border);
  return ui::Vector2i(static_cast<int>(offset.x), static_cast<int>(offset.y) - 4);
}

void DraftInput::Put(const std::string& text, const size_t caret_byte) const {
  ui::ElementFormControlTextArea* draft = Find(context_);
  if (!draft) {
    return;
  }
  draft->SetValue(text.c_str());
  const ui::String value = draft->GetValue();
  const int caret = ui::StringUtilities::ConvertByteOffsetToCharacterOffset(value, static_cast<int>(caret_byte));
  draft->Focus();
  draft->SetSelectionRange(caret, caret);
}

bool DraftInput::SetText(const std::string& text) const {
  ui::ElementFormControlTextArea* draft = Find(context_);
  if (!draft) {
    return false;
  }
  draft->SetValue(text.c_str());
  return true;
}

void DraftInput::CaretToEnd() const {
  if (ui::ElementFormControlTextArea* draft = Find(context_)) {
    const ui::String value = draft->GetValue();
    const int end = ui::StringUtilities::ConvertByteOffsetToCharacterOffset(value, static_cast<int>(value.size()));
    draft->SetSelectionRange(end, end);
  }
}

void DraftInput::Focus() const {
  if (ui::ElementFormControlTextArea* draft = Find(context_)) {
    draft->Focus();
  }
}

void DraftInput::FocusAtEnd() const {
  Focus();
  CaretToEnd();
}

void DraftInput::Blur() const {
  if (ui::ElementFormControlTextArea* draft = Find(context_)) {
    draft->Blur();
  }
}

bool DraftInput::Focused() const {
  ui::Element* focus = context_ ? context_->GetFocusElement() : nullptr;
  return focus && focus->GetId() == "draft-input";
}

} // namespace pp::dude::view
