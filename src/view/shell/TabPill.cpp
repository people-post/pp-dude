#include "view/shell/TabPill.h"

#include <cstdio>
#include <utility>

namespace pp::dude::view {
namespace {

constexpr const char* kPillId = "shell-nav-pill"; // nav_rail.rml, the phone branch

ui::Element* Pill(ui::Element* document) {
  return document ? document->GetElementById(kPillId) : nullptr;
}

std::string Percent(const float share) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.3f%%", share * 100.f);
  return text;
}

} // namespace

TabPill::TabPill(std::function<Clock::time_point()> now) : now_(std::move(now)) {}

bool TabPill::OnBarMounted(ui::Element* document, const std::string& tab) {
  ui::Element* pill = Pill(document);
  // The capsule holds the pill's track and the segments side by side (nav_rail.rml).
  ui::Element* capsule = pill && pill->GetParentNode() ? pill->GetParentNode()->GetParentNode() : nullptr;
  if (!capsule) {
    return false;
  }
  int count = 0;
  int chosen = -1;
  for (int i = 0; i < capsule->GetNumChildren(); ++i) {
    ui::Element* child = capsule->GetChild(i);
    // A segment is a tab (`tab`), unless it is the rail's only (Contacts, `capsule="no"`): the list of tabs is one for
    // the capsule and the rail (AL007), and keeps what the capsule does not show hidden in it.
    const ui::String tab_of = child->GetAttribute<ui::String>("tab", "");
    if (tab_of.empty() || child->GetAttribute<ui::String>("capsule", "") == "no") {
      continue;
    }
    if (tab_of == tab) {
      chosen = count;
    }
    ++count;
  }
  if (count == 0 || chosen < 0) {
    return false;
  }
  share_ = 1.f / static_cast<float>(count);
  const Clock::time_point now = now_();
  motion_.MoveTo(static_cast<float>(chosen) * share_, now);
  return Apply(document, now);
}

bool TabPill::OnPressedAgain(ui::Element* document) {
  const Clock::time_point now = now_();
  motion_.Press(now);
  return Apply(document, now);
}

bool TabPill::OnFrame(ui::Element* document) {
  if (!moving_) {
    return false; // at rest: the pill already shows its last pose
  }
  return Apply(document, now_()); // the frame the motion ends in writes its end pose too
}

bool TabPill::Apply(ui::Element* document, const Clock::time_point now) {
  moving_ = motion_.Moving(now);
  ui::Element* pill = Pill(document);
  if (!pill) {
    return moving_;
  }
  const TabPillMotion::Pose pose = motion_.At(now);
  pill->SetProperty("left", Percent(pose.left));
  pill->SetProperty("width", Percent(share_));
  if (pose.scale == 1.f) {
    pill->RemoveProperty("transform");
  } else {
    char scale[48];
    std::snprintf(scale, sizeof(scale), "scale(%.4f)", pose.scale);
    pill->SetProperty("transform", scale);
  }
  return moving_;
}

} // namespace pp::dude::view
