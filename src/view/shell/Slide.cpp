#include "view/shell/Slide.h"

#include <ui/dom/Element.h>
#include <ui/dom/Event.h>
#include <ui/dom/EventListener.h>
#include <ui/style/Property.h>
#include <ui/style/Transform.h>
#include <ui/style/TransformPrimitive.h>

#include <algorithm>

namespace pp::dude::view {
namespace {

constexpr const char* kDimClass = "shell-under-dim";
constexpr const char* kScrimClass = "shell-scrim";
// "At once" is an animation too short to see: it replaces a running one, which a plain inline value would not stop.
constexpr float kAtOnceSeconds = 0.001f;

const char* PropertyName(const Slide::Channel channel) {
  return channel == Slide::Channel::Opacity ? "opacity" : "transform";
}

ui::Property Value(const Slide::Channel channel, const float value) {
  switch (channel) {
    case Slide::Channel::TranslateX:
      return ui::Transform::MakeProperty({ui::Transforms::TranslateX(value, ui::Unit::DP)});
    case Slide::Channel::TranslateY:
      return ui::Transform::MakeProperty({ui::Transforms::TranslateY(value, ui::Unit::DP)});
    case Slide::Channel::Opacity:
      break;
  }
  return ui::Property(value, ui::Unit::NUMBER);
}

/**
 * At the end of a slide that came to rest shown, the element's value goes back to the stylesheet (which puts it in
 * the same place). One listener for every element: it keeps nothing.
 */
class HandBack final : public ui::EventListener {
public:
  void ProcessEvent(ui::Event& event) override {
    ui::Element* element = event.GetCurrentElement();
    if (!element || event.GetTargetElement() != element) {
      return; // a child's animation, bubbling up
    }
    const ui::String property = event.GetParameter<ui::String>("property", "");
    if (property == "transform" || property == "opacity") {
      element->RemoveProperty(property);
    }
  }
};

HandBack& TheHandBack() {
  static HandBack hand_back;
  return hand_back;
}

void SetHandBack(ui::Element* element, const bool on) {
  element->RemoveEventListener(ui::EventId::Animationend, &TheHandBack());
  if (on) {
    element->AddEventListener(ui::EventId::Animationend, &TheHandBack());
  }
}

ui::Element* FirstWithClass(ui::Element* root, const char* name) {
  if (!root) {
    return nullptr;
  }
  ui::ElementList found;
  root->GetElementsByClassName(found, name);
  return found.empty() ? nullptr : found.front();
}

/** `sheet`'s scrim: the layer's own, beside it. */
ui::Element* ScrimBeside(ui::Element* sheet) {
  ui::Element* layer = sheet ? sheet->GetParentNode() : nullptr;
  if (!layer) {
    return nullptr;
  }
  for (int i = 0; i < layer->GetNumChildren(); ++i) {
    ui::Element* child = layer->GetChild(i);
    if (child != sheet && child->IsClassSet(kScrimClass)) {
      return child;
    }
  }
  return nullptr;
}

/**
 * How dim a scrim is shown: its stylesheet's (a sheet's stop dims less; 1 for one not styled yet), never the value a
 * running or held slide gave it. That inline value goes now: the slide being built sets its own.
 */
float ShownOpacity(ui::Element* scrim) {
  if (!scrim) {
    return 1.f;
  }
  scrim->RemoveProperty("opacity");
  const ui::Property* opacity = scrim->GetProperty("opacity");
  return opacity ? opacity->Get<float>() : 1.f;
}

} // namespace

float Slide::Track::At(const float progress) const {
  return shown + (hidden - shown) * std::clamp(progress, 0.f, 1.f) + 0.f; // + 0: never "-0"
}

Slide Slide::Push(ui::Element* page, ui::Element* under, const float width_dp) {
  const float width = std::max(0.f, width_dp);
  Slide slide(Motion::kPush);
  slide.With(page, Channel::TranslateX, 0.f, width);
  slide.With(under, Channel::TranslateX, -width * kUnderShiftPercent / 100.f, 0.f);
  slide.With(FirstWithClass(under, kDimClass), Channel::Opacity, 1.f, 0.f); // dimmed while covered
  return slide;
}

Slide Slide::Drawer(ui::Element* drawer, ui::Element* scrim, const float window_width_dp) {
  Slide slide(Motion::kDrawer);
  slide.With(drawer, Channel::TranslateX, 0.f, -std::max(0.f, window_width_dp));
  slide.With(scrim, Channel::Opacity, ShownOpacity(scrim), 0.f);
  return slide;
}

Slide Slide::Sheet(ui::Element* sheet, ui::Element* scrim, const float travel_dp) {
  Slide slide(Motion::kSheet);
  slide.With(sheet, Channel::TranslateY, 0.f, std::max(0.f, travel_dp));
  slide.With(scrim, Channel::Opacity, ShownOpacity(scrim), 0.f);
  return slide;
}

Slide Slide::Sheet(ui::Element* sheet, const float travel_dp) {
  return Sheet(sheet, ScrimBeside(sheet), travel_dp);
}

Slide& Slide::With(ui::Element* element, const Channel channel, const float shown, const float hidden) {
  if (element) {
    tracks_.push_back(Track{element, channel, shown, hidden});
  }
  return *this;
}

void Slide::Play(const float from, const float to) const {
  Run(from, to, spec_.seconds);
  for (const Track& track : tracks_) {
    SetHandBack(track.element, to <= 0.f);
  }
}

void Slide::Hold(const float progress) const {
  for (const Track& track : tracks_) {
    SetHandBack(track.element, false); // held off home: the value stays where the finger has it
  }
  Run(progress, progress, kAtOnceSeconds);
}

void Slide::Run(const float from, const float to, const float seconds) const {
  const ui::Tween curve = Motion::Curve();
  for (const Track& track : tracks_) {
    const ui::Property start = Value(track.channel, track.At(from));
    track.element->Animate(PropertyName(track.channel), Value(track.channel, track.At(to)), seconds, curve, 1, false,
                           0.f, &start);
  }
}

} // namespace pp::dude::view
