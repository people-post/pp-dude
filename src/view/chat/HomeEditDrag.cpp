#include "view/chat/HomeEditDrag.h"

#include <ui/base/Tween.h>
#include <ui/dom/Element.h>
#include <ui/dom/Event.h>
#include <ui/style/Property.h>
#include <ui/style/Transform.h>

#include <algorithm>
#include <cmath>

namespace pp::dude::view {

namespace {

constexpr float kHomeEditLift = 1.03f;
constexpr float kHomeEditSlideSeconds = 0.2f;
constexpr float kHomeEditFollowSeconds = 0.05f;

ui::Property HomeEditRowTransform(const float dy_px, const float scale) {
  return ui::Transform::MakeProperty({ui::Transforms::TranslateY(dy_px, ui::Unit::PX), ui::Transforms::Scale2D(scale)});
}

const ui::Tween kHomeEditEase(ui::Tween::Cubic, ui::Tween::Out);

/** A row's slot centre on the page, px (transforms do not move the layout box). */
float SlotCentre(ui::Element* row) {
  return row->GetAbsoluteOffset(ui::BoxArea::Border).y + row->GetBox().GetSize(ui::BoxArea::Border).y * 0.5f;
}

/** The rows on Home in `card`, in order: the list's hidden template row (data-for) is left out. */
ui::ElementList HomeEditRows(ui::Element* card) {
  ui::ElementList all;
  card->QuerySelectorAll(all, ".home-edit-row");
  ui::ElementList rows;
  for (ui::Element* row : all) {
    if (row->IsVisible()) {
      rows.push_back(row);
    }
  }
  return rows;
}

} // namespace

void HomeEditDrag::Start() {
  grabbed_ = false;
}

std::optional<size_t> HomeEditDrag::Nearest(ui::Event& event, const size_t held) {
  // The rows on Home in the card the handle is in.
  ui::Element* card = event.GetCurrentElement();
  while (card && !card->IsClassSet("home-edit-card")) {
    card = card->GetParentNode();
  }
  if (!card) {
    return std::nullopt;
  }
  card_ = card->GetObserverPtr();
  const float y = static_cast<float>(event.GetParameter<int>("mouse_y", 0));
  const ui::ElementList rows = HomeEditRows(card);
  if (held >= rows.size()) {
    return std::nullopt;
  }
  if (!grabbed_) {
    // Where on the row the finger is (a handle is on the row, so at most half its height from the centre).
    const float half = rows[held]->GetBox().GetSize(ui::BoxArea::Border).y * 0.5f;
    grab_px_ = std::clamp(y - SlotCentre(rows[held]), -half, half);
    grabbed_ = true;
  }
  // The row's centre where the finger holds it, kept between the first and last slots.
  held_px_ = std::clamp(y - grab_px_, SlotCentre(rows.front()), SlotCentre(rows.back()));
  size_t nearest = held;
  float nearest_distance = std::abs(SlotCentre(rows[held]) - held_px_);
  for (size_t i = 0; i < rows.size(); ++i) {
    const float distance = std::abs(SlotCentre(rows[i]) - held_px_);
    if (distance < nearest_distance) {
      nearest = i;
      nearest_distance = distance;
    }
  }
  return nearest;
}

void HomeEditDrag::Follow(const size_t from, const size_t to) {
  ui::Element* card = card_.get();
  if (!card) {
    return;
  }
  const ui::ElementList rows = HomeEditRows(card);
  if (from >= rows.size() || to >= rows.size()) {
    return;
  }
  const bool down = to > from;
  const size_t lo = down ? from : to + 1;
  const size_t hi = down ? to : from + 1;
  for (size_t i = from == to ? hi : lo; i < hi; ++i) {
    const size_t was = down ? i + 1 : i - 1;
    const ui::Property start = HomeEditRowTransform(SlotCentre(rows[was]) - SlotCentre(rows[i]), 1.f);
    rows[i]->Animate("transform", HomeEditRowTransform(0.f, 1.f), kHomeEditSlideSeconds, kHomeEditEase, 1, false, 0.f,
                     &start);
  }
  // The held row follows the finger (a short ease smooths the touch samples).
  rows[to]->Animate("transform", HomeEditRowTransform(held_px_ - SlotCentre(rows[to]), kHomeEditLift),
                    kHomeEditFollowSeconds, kHomeEditEase);
}

void HomeEditDrag::End(const std::optional<size_t> held) {
  if (ui::Element* card = card_.get(); card && grabbed_ && held) {
    const ui::ElementList rows = HomeEditRows(card);
    if (*held < rows.size()) {
      rows[*held]->Animate("transform", HomeEditRowTransform(0.f, 1.f), kHomeEditSlideSeconds, kHomeEditEase);
    }
  }
  card_ = nullptr;
  grabbed_ = false;
}

} // namespace pp::dude::view
