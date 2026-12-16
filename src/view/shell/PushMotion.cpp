#include "view/shell/PushMotion.h"

#include <ui/base/Tween.h>
#include <ui/style/Transform.h>
#include <ui/style/TransformPrimitive.h>

#include <algorithm>

namespace pp::dude::view {
namespace {

constexpr const char* kDimClass = "shell-under-dim";
// "At once" is an animation too short to see: it replaces a running one, which a plain inline value would not stop.
constexpr float kAtOnceSeconds = 0.001f;

ui::Property TranslateX(const float dp) {
  return ui::Transform::MakeProperty({ui::Transforms::TranslateX(dp, ui::Unit::DP)});
}

ui::Element* Dim(ui::Element* under) {
  ui::ElementList found;
  under->GetElementsByClassName(found, kDimClass);
  return found.empty() ? nullptr : found.front();
}

/** Moves `e` across from `from_dp` to `to_dp`. */
void Move(ui::Element* e, const float from_dp, const float to_dp, const float seconds) {
  if (!e) {
    return;
  }
  const ui::Tween tween(ui::Tween::Cubic, ui::Tween::Out);
  const ui::Property from = TranslateX(from_dp);
  e->Animate("transform", TranslateX(to_dp), seconds, tween, 1, false, 0.f, &from);
}

/** Moves the page under (and its dim) as the pushed page goes from `from_dx_dp` to `to_dx_dp`. */
void MoveUnder(ui::Element* under, const float from_dx_dp, const float to_dx_dp, const float width_dp,
               const float seconds) {
  if (!under) {
    return;
  }
  Move(under, PushMotion::UnderOffsetDp(from_dx_dp, width_dp), PushMotion::UnderOffsetDp(to_dx_dp, width_dp), seconds);
  if (ui::Element* dim = Dim(under)) {
    // Fully dimmed while covered, clear when uncovered.
    auto covered = [width_dp](const float dx_dp) {
      return width_dp > 0.f ? 1.f - std::clamp(dx_dp / width_dp, 0.f, 1.f) : 1.f;
    };
    const ui::Tween tween(ui::Tween::Cubic, ui::Tween::Out);
    const ui::Property from(covered(from_dx_dp), ui::Unit::NUMBER);
    dim->Animate("opacity", ui::Property(covered(to_dx_dp), ui::Unit::NUMBER), seconds, tween, 1, false, 0.f, &from);
  }
}

} // namespace

void PushMotion::SlideIn(ui::Element* page, ui::Element* under, const float width_dp) {
  Move(page, width_dp, 0.f, kSeconds);
  MoveUnder(under, width_dp, 0.f, width_dp, kSeconds);
}

void PushMotion::SlideOut(ui::Element* page, ui::Element* under, const float from_dp, const float width_dp) {
  Move(page, from_dp, width_dp, kSeconds);
  MoveUnder(under, from_dp, width_dp, width_dp, kSeconds);
}

void PushMotion::SlideBack(ui::Element* page, ui::Element* under, const float from_dp, const float width_dp) {
  Move(page, from_dp, 0.f, kSeconds);
  MoveUnder(under, from_dp, 0.f, width_dp, kSeconds);
}

void PushMotion::Follow(ui::Element* page, ui::Element* under, const float dx_dp, const float width_dp) {
  Move(page, dx_dp, dx_dp, kAtOnceSeconds);
  MoveUnder(under, dx_dp, dx_dp, width_dp, kAtOnceSeconds);
}

float PushMotion::UnderOffsetDp(const float dx_dp, const float width_dp) {
  if (width_dp <= 0.f) {
    return 0.f;
  }
  const float covered = 1.f - std::clamp(dx_dp / width_dp, 0.f, 1.f);
  return -width_dp * kUnderShiftPercent / 100.f * covered + 0.f; // + 0: never "-0"
}

} // namespace pp::dude::view
