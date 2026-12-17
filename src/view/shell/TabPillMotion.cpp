#include "view/shell/TabPillMotion.h"

#include "view/shell/Motion.h"

#include <algorithm>

namespace pp::dude::view {
namespace {

using Seconds = std::chrono::duration<float>;

float Progress(const TabPillMotion::Clock::time_point start, const TabPillMotion::Clock::time_point now,
               const float seconds) {
  return std::clamp(Seconds(now - start).count() / seconds, 0.f, 1.f);
}

// The swell takes a press's time (Motion::kPress); the settle back twice that, so the size is seen.
constexpr float kSettleFactor = 2.f;

} // namespace

void TabPillMotion::MoveTo(const float left, const Clock::time_point now) {
  if (!placed_) {
    placed_ = true;
    from_ = to_ = left;
    return;
  }
  if (left == to_) {
    return;
  }
  from_ = SlideLeft(now);
  to_ = left;
  slide_started_ = now;
}

void TabPillMotion::Press(const Clock::time_point now) {
  pressed_at_ = now;
}

TabPillMotion::Pose TabPillMotion::At(const Clock::time_point now) const {
  return {.left = SlideLeft(now), .scale = PressScale(now)};
}

bool TabPillMotion::Moving(const Clock::time_point now) const {
  const bool sliding = from_ != to_ && Progress(slide_started_, now, Motion::kTabSlide.seconds) < 1.f;
  const bool swelling =
      pressed_at_ && Progress(*pressed_at_, now, Motion::kPress.seconds * (1.f + kSettleFactor)) < 1.f;
  return sliding || swelling;
}

float TabPillMotion::SlideLeft(const Clock::time_point now) const {
  if (from_ == to_) {
    return to_;
  }
  const float eased = Motion::Curve()(Progress(slide_started_, now, Motion::kTabSlide.seconds));
  return from_ + (to_ - from_) * eased;
}

float TabPillMotion::PressScale(const Clock::time_point now) const {
  if (!pressed_at_) {
    return 1.f;
  }
  const float swell = Motion::kPress.seconds;
  const float elapsed = Seconds(now - *pressed_at_).count();
  if (elapsed < swell) {
    return 1.f + (kPressScale - 1.f) * Motion::Curve()(Progress(*pressed_at_, now, swell));
  }
  const float back = Motion::Curve()(std::clamp((elapsed - swell) / (swell * kSettleFactor), 0.f, 1.f));
  return kPressScale + (1.f - kPressScale) * back;
}

} // namespace pp::dude::view
