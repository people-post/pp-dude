#include "view/chat/VoiceBubbleDom.h"

#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

#include <algorithm>

namespace pp::dude::view {

void ShowVoiceBubble(const ElementLookup& element, const std::string& key, const VoiceBubbleShown& shown) {
  if (!element) {
    return;
  }
  const std::string percent = std::to_string(shown.fill_percent) + "%";
  if (ui::Element* fill = element("vf-" + key)) {
    fill->SetProperty("width", percent);
  }
  if (ui::Element* knob = element("vn-" + key)) {
    knob->SetProperty("left", percent);
  }
  if (shown.time) {
    if (ui::Element* time = element("vt-" + key)) {
      time->SetInnerRML(*shown.time);
    }
  }
  if (shown.playing) {
    if (ui::Element* button = element("vp-" + key)) {
      button->SetClass("chat-voice-play--playing", *shown.playing);
    }
  }
}

double SeekFractionAt(const float x, const float left, const float width) {
  if (width <= 0.f) {
    return 0.0;
  }
  return std::clamp(static_cast<double>(x - left) / static_cast<double>(width), 0.0, 1.0);
}

VoiceSeekDrag::~VoiceSeekDrag() {
  Cancel();
}

std::optional<double> VoiceSeekDrag::Begin(ui::Event& press, const std::string& key) {
  Cancel();
  ui::Element* target = press.GetTargetElement();
  ui::ElementDocument* doc = target ? target->GetOwnerDocument() : nullptr;
  if (doc == nullptr || key.empty()) {
    return std::nullopt;
  }
  key_ = key;
  const std::optional<double> fraction = PointerFraction(press);
  if (!fraction) {
    key_.clear();
    return std::nullopt;
  }
  doc_ = doc;
  doc->AddEventListener(ui::EventId::Mousemove, this, true);
  doc->AddEventListener(ui::EventId::Mouseup, this, true);
  return fraction;
}

void VoiceSeekDrag::Cancel() {
  key_.clear();
  if (doc_ != nullptr) {
    removing_ = true;
    doc_->RemoveEventListener(ui::EventId::Mousemove, this, true);
    doc_->RemoveEventListener(ui::EventId::Mouseup, this, true);
    removing_ = false;
    doc_ = nullptr;
  }
}

std::optional<double> VoiceSeekDrag::PointerFraction(ui::Event& ev) const {
  ui::Element* track = ports_.element ? ports_.element("vk-" + key_) : nullptr;
  if (track == nullptr) {
    return std::nullopt;
  }
  // The pointer and the element are in the same pixels (the window's), so no density is needed.
  return SeekFractionAt(static_cast<float>(ev.GetParameter<int>("mouse_x", 0)), track->GetAbsoluteLeft(),
                        track->GetOffsetWidth());
}

void VoiceSeekDrag::ProcessEvent(ui::Event& event) {
  if (key_.empty()) {
    return;
  }
  switch (event.GetId()) {
    case ui::EventId::Mousemove:
      if (const std::optional<double> fraction = PointerFraction(event)) {
        if (ports_.moved) {
          ports_.moved(*fraction);
        }
      }
      break;
    case ui::EventId::Mouseup: {
      const std::optional<double> fraction = PointerFraction(event);
      Cancel();
      if (ports_.released) {
        ports_.released(fraction);
      }
      break;
    }
    default:
      break;
  }
}

void VoiceSeekDrag::OnDetach(ui::Element* element) {
  if (!removing_ && element != nullptr && element == doc_) {
    doc_ = nullptr; // the document is being destroyed: forget it without touching it
    key_.clear();
    if (ports_.lost) {
      ports_.lost();
    }
  }
}

} // namespace pp::dude::view
