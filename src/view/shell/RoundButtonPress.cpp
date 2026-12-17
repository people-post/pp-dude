#include "view/shell/RoundButtonPress.h"

#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

#include <algorithm>
#include "view/shell/Motion.h"

namespace pp::dude::view {
namespace {

constexpr const char* kRoundButtonClass = "shell-circle-btn";

/** The round button (or kHoldClass button) `element` is in (itself, its disc or its icon); nullptr if none. */
ui::Element* RoundButtonOf(ui::Element* element) {
  for (ui::Element* up = element; up; up = up->GetParentNode()) {
    if (up->IsClassSet(kRoundButtonClass) || up->IsClassSet(RoundButtonPress::kHoldClass)) {
      return up;
    }
  }
  return nullptr;
}

bool Inside(ui::Element* element, const ui::Element* ancestor) {
  for (ui::Element* up = element; up; up = up->GetParentNode()) {
    if (up == ancestor) {
      return true;
    }
  }
  return false;
}

std::chrono::nanoseconds SwellTime() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<double>(Motion::kPress.seconds));
}

} // namespace

RoundButtonPress::RoundButtonPress(std::function<Clock::time_point()> now) : now_(std::move(now)) {}

RoundButtonPress::~RoundButtonPress() {
  Detach();
}

void RoundButtonPress::Attach(ui::ElementDocument* document) {
  if (document == document_) {
    return;
  }
  Detach();
  document_ = document;
  if (!document_) {
    return;
  }
  document_->AddEventListener(ui::EventId::Mousedown, this, true);
  document_->AddEventListener(ui::EventId::Mouseup, this, true);
  document_->AddEventListener(ui::EventId::Click, this, true);
}

void RoundButtonPress::Detach() {
  Forget();
  if (!document_) {
    return;
  }
  ui::ElementDocument* document = document_;
  document_ = nullptr;
  removing_ = true;
  document->RemoveEventListener(ui::EventId::Mousedown, this, true);
  document->RemoveEventListener(ui::EventId::Mouseup, this, true);
  document->RemoveEventListener(ui::EventId::Click, this, true);
  removing_ = false;
}

void RoundButtonPress::Forget() {
  click_waits_ = false;
  if (!button_) {
    return;
  }
  ui::Element* button = button_;
  button_ = nullptr;
  button->SetClass(kPressedClass, false);
  removing_ = true;
  button->RemoveEventListener(ui::EventId::Mouseover, this);
  removing_ = false;
}

bool RoundButtonPress::SwellDone() const {
  return now_() >= pressed_at_ + SwellTime();
}

void RoundButtonPress::PlayWaitingClick() {
  if (!button_ || !click_waits_) {
    return;
  }
  // The mark goes first, so the button springs back as its action starts; the click may destroy it.
  ui::Element* button = button_;
  Forget();
  clicking_ = true;
  button->Click();
  clicking_ = false;
}

void RoundButtonPress::Tick() {
  if (!button_ || !SwellDone()) {
    return;
  }
  if (click_waits_) {
    PlayWaitingClick();
  } else if (!finger_down_) {
    Forget();
  }
}

std::optional<double> RoundButtonPress::SecondsUntilDue() const {
  if (!button_ || (finger_down_ && !click_waits_)) {
    return std::nullopt; // nothing, or the finger's release wakes the shell
  }
  const double left = std::chrono::duration<double>(pressed_at_ + SwellTime() - now_()).count();
  return std::max(0.0, left);
}

void RoundButtonPress::OnDetach(ui::Element* element) {
  if (removing_) {
    return;
  }
  if (element == button_) {
    button_ = nullptr; // destroyed: no mark to drop, no click to play
    click_waits_ = false;
  } else if (element == document_) {
    document_ = nullptr;
  }
}

void RoundButtonPress::ProcessEvent(ui::Event& event) {
  if (event.GetCurrentElement() != document_) {
    return; // the ride on the button is only to hear it go
  }
  switch (event.GetId()) {
    case ui::EventId::Mousedown: {
      if (event.GetParameter<int>("button", 0) != 0) {
        return;
      }
      PlayWaitingClick(); // a tap before the last one's swell is done: the last one acts now
      Forget();
      ui::Element* button = RoundButtonOf(event.GetTargetElement());
      if (!button || button->HasAttribute("disabled")) {
        return;
      }
      button_ = button;
      button_->AddEventListener(ui::EventId::Mouseover, this); // OnDetach tells when it is destroyed
      button_->SetClass(kPressedClass, true);
      pressed_at_ = now_();
      finger_down_ = true;
      break;
    }
    case ui::EventId::Mouseup:
      finger_down_ = false;
      if (button_ && !click_waits_ && SwellDone()) {
        Forget(); // held past the swell: it springs back with the release, as :active does
      }
      break;
    case ui::EventId::Click:
      if (clicking_ || !button_ || !Inside(event.GetTargetElement(), button_) || SwellDone()) {
        return;
      }
      event.StopPropagation();
      click_waits_ = true;
      break;
    default:
      break;
  }
}

} // namespace pp::dude::view
