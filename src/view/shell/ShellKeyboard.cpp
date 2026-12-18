#include "view/shell/ShellKeyboard.h"

#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

#include "view/ShellInterruption.h"
#include "view/ShellLayout.h"
#include "view/shell/ShellBaseHide.h"

#include <utility>

namespace pp::dude::view {

std::string ShellKeyboard::FrontOf(const ShellState& state) {
  if (state.pin_gate.active) {
    return "pin";
  }
  if (state.call_ring.active) {
    return "ring";
  }
  // The call page over everything: on phones while it is full screen (not the bar), in the wide layout while its picture
  // fills the window.
  const bool call_covers = state.layout_mode == LayoutMode::Compact
                               ? ShellBaseHide::ShouldHide(state)
                               : ShellInterruption::Top(state) == InterruptionKind::LiveSessionOn;
  if (call_covers) {
    return "call";
  }
  if (state.dialog.active) {
    return "dialog";
  }
  if (!state.overlay_stack.empty()) {
    return "layer:" + std::to_string(state.overlay_stack.back().id);
  }
  std::string front = "tab:";
  front += state.nav_tab_str.c_str();
  if (state.layout_mode == LayoutMode::Compact && state.ai_drawer_open) {
    return front + "/drawer";
  }
  if (state.layout_mode == LayoutMode::Expanded) {
    front += "/pane:";
    front += state.primary_pane_key.c_str();
  }
  const NavStack& stack = ShellLayout::Stack(state);
  if (const NavEntry* top = stack.Top()) {
    switch (top->kind) {
      case NavEntryKind::Chat:
        // Not the thread: a new chat's thread is made by its first message, while the chat stays in front.
        front += "/chat";
        break;
      case NavEntryKind::Page:
        front += "/page:" + std::to_string(top->page.id);
        break;
      case NavEntryKind::Section:
        front += "/section:" + top->section;
        break;
    }
  }
  if (state.layout_mode == LayoutMode::Compact && state.auxiliary_open && !stack.HasPages()) {
    front += "/sheet"; // the chat's sheet, over the chat
  }
  return front;
}

ShellKeyboard::ShellKeyboard(std::function<std::string()> front, std::function<bool()> applies)
    : front_(std::move(front)), applies_(std::move(applies)) {}

ShellKeyboard::~ShellKeyboard() {
  Detach();
}

void ShellKeyboard::Attach(ui::ElementDocument* document) {
  if (document == document_) {
    return;
  }
  Detach();
  document_ = document;
  if (document_) {
    // Focus does not bubble; the capture phase passes the document on its way to the field.
    document_->AddEventListener(ui::EventId::Focus, this, true);
  }
}

void ShellKeyboard::Detach() {
  if (!document_) {
    return;
  }
  ui::ElementDocument* document = std::exchange(document_, nullptr);
  document->RemoveEventListener(ui::EventId::Focus, this, true);
}

void ShellKeyboard::Take() {
  owner_ = front_();
}

bool ShellKeyboard::OwnerLeft() {
  if (!owner_ || *owner_ == front_()) {
    return false;
  }
  owner_.reset();
  return true;
}

void ShellKeyboard::ProcessEvent(ui::Event& event) {
  if (event.GetId() != ui::EventId::Focus || !TypesText(event.GetTargetElement()) || !applies_()) {
    return;
  }
  Take();
}

void ShellKeyboard::OnDetach(ui::Element* element) {
  if (element && element == document_) {
    document_ = nullptr;
  }
}

bool ShellKeyboard::TypesText(const ui::Element* element) {
  if (!element) {
    return false;
  }
  const ui::String& tag = element->GetTagName();
  if (tag == "textarea") {
    return true;
  }
  if (tag != "input") {
    return false;
  }
  const ui::String type = element->GetAttribute<ui::String>("type", "text");
  return type == "text" || type == "password" || type == "search" || type == "email" || type == "url" ||
         type == "tel" || type == "number";
}

} // namespace pp::dude::view
