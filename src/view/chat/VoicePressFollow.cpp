#include "view/chat/VoicePressFollow.h"

#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

namespace pp::dude::view {

PointerPx PointerOf(ui::Event& event) {
  return {static_cast<float>(event.GetParameter<int>("mouse_x", 0)),
          static_cast<float>(event.GetParameter<int>("mouse_y", 0))};
}

VoicePressFollow::~VoicePressFollow() {
  Unfollow();
}

void VoicePressFollow::Arm(ui::Event& press) {
  ui::Element* target = press.GetTargetElement();
  armed_ = target ? target->GetOwnerDocument() : nullptr;
}

void VoicePressFollow::Follow() {
  Unfollow();
  if (!armed_) {
    return;
  }
  document_ = armed_;
  document_->AddEventListener(ui::EventId::Mousemove, this, true);
  document_->AddEventListener(ui::EventId::Mouseup, this, true);
}

void VoicePressFollow::Unfollow() {
  if (!document_) {
    return;
  }
  document_->RemoveEventListener(ui::EventId::Mousemove, this, true);
  document_->RemoveEventListener(ui::EventId::Mouseup, this, true);
  document_ = nullptr;
}

void VoicePressFollow::ProcessEvent(ui::Event& event) {
  switch (event.GetId()) {
    case ui::EventId::Mousemove:
      if (ports_.moved) {
        const PointerPx at = PointerOf(event);
        ports_.moved(at.x, at.y);
      }
      break;
    case ui::EventId::Mouseup:
      if (ports_.released) {
        ports_.released();
      }
      break;
    default:
      break;
  }
}

} // namespace pp::dude::view
