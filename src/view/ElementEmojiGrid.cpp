#include "view/ElementEmojiGrid.h"

#include <ui/base/FontMetrics.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementInstancer.h>
#include <ui/dom/Factory.h>
#include <ui/font/FontEngineInterface.h>
#include <ui/font/TextShapingContext.h>
#include <ui/paint/Mesh.h>
#include <ui/paint/RenderManager.h>
#include <ui/style/ComputedValues.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pp::dude::view {

ElementEmojiGrid::ElementEmojiGrid(const ui::String& tag) : ui::Element(tag) {}

void ElementEmojiGrid::SetGrid(std::shared_ptr<const EmojiKeyboardGrid> grid) {
  if (grid == grid_) {
    return;
  }
  grid_ = std::move(grid);
  DropShapes();
}

float ElementEmojiGrid::ColumnPx() const {
  const ui::Context* context = GetContext();
  return EmojiKeyboardGrid::kColumnDp * (context ? context->GetDensityIndependentPixelRatio() : 1.f);
}

ui::Vector2f ElementEmojiGrid::PlaceSize() {
  return {ColumnPx(), GetBox().GetSize(ui::BoxArea::Content).y / static_cast<float>(EmojiKeyboardGrid::kRows)};
}

ui::Vector2f ElementEmojiGrid::PlaceOrigin(const Place place) {
  const ui::Vector2f size = PlaceSize();
  return GetAbsoluteOffset(ui::BoxArea::Content) +
         ui::Vector2f(static_cast<float>(place.column) * size.x, static_cast<float>(place.row) * size.y);
}

std::optional<ElementEmojiGrid::Place> ElementEmojiGrid::PlaceAt(const ui::Vector2f point) {
  const ui::Vector2f size = PlaceSize();
  if (!grid_ || size.x <= 0.f || size.y <= 0.f) {
    return std::nullopt;
  }
  const ui::Vector2f local = point - GetAbsoluteOffset(ui::BoxArea::Content);
  if (local.x < 0.f || local.y < 0.f) {
    return std::nullopt;
  }
  const Place place{static_cast<size_t>(local.x / size.x), static_cast<size_t>(local.y / size.y)};
  if (!grid_->At(place.column, place.row)) {
    return std::nullopt;
  }
  return place;
}

const std::string* ElementEmojiGrid::GlyphAt(const ui::Vector2f point) {
  const std::optional<Place> place = PlaceAt(point);
  return place ? grid_->At(place->column, place->row) : nullptr;
}

ElementEmojiGrid::Shape& ElementEmojiGrid::ShapeOf(const size_t column, const size_t row, ui::RenderManager& manager) {
  Shape& shape = shapes_[column * EmojiKeyboardGrid::kRows + row];
  if (shape.made) {
    return shape;
  }
  shape.made = true;
  const std::string* glyph = grid_->At(column, row);
  if (!glyph) {
    return shape;
  }
  const ui::ComputedValues& computed = GetComputedValues();
  const ui::TextShapingContext shaping{computed.language(), computed.direction(), computed.font_kerning(),
                                       computed.letter_spacing()};
  ui::TexturedMeshList meshes;
  shape.width = static_cast<float>(ui::GetFontEngineInterface()->GenerateString(manager, shaped_face_, effects_, *glyph,
                                                                                ui::Vector2f(0.f, 0.f), shaped_colour_,
                                                                                computed.opacity(), shaping, meshes));
  shape.meshes.reserve(meshes.size());
  for (ui::TexturedMesh& mesh : meshes) {
    shape.meshes.emplace_back(manager.MakeGeometry(std::move(mesh.mesh)), mesh.texture);
  }
  return shape;
}

void ElementEmojiGrid::OnRender() {
  ui::RenderManager* manager = GetRenderManager();
  const ui::FontFaceHandle face = GetFontFaceHandle();
  if (!manager || !grid_ || grid_->ColumnCount() == 0 || face == 0) {
    return;
  }
  ui::FontEngineInterface& fonts = *ui::GetFontEngineInterface();
  const ui::ComputedValues& computed = GetComputedValues();
  const ui::ColourbPremultiplied colour = computed.color().ToPremultiplied(computed.opacity());
  const int version = fonts.GetVersion(face);
  if (face != shaped_face_ || version != shaped_version_ || colour != shaped_colour_) {
    DropShapes();
    static const ui::FontEffectList no_effects;
    shaped_face_ = face;
    shaped_version_ = version;
    shaped_colour_ = colour;
    effects_ = fonts.PrepareFontEffects(face, no_effects);
  }
  if (shapes_.size() != grid_->ColumnCount() * EmojiKeyboardGrid::kRows) {
    shapes_.resize(grid_->ColumnCount() * EmojiKeyboardGrid::kRows);
  }

  const ui::Vector2f origin = GetAbsoluteOffset(ui::BoxArea::Content);
  const float column_px = ColumnPx();
  const float row_px = GetBox().GetSize(ui::BoxArea::Content).y / static_cast<float>(EmojiKeyboardGrid::kRows);
  if (column_px <= 0.f || row_px <= 0.f) {
    return;
  }
  // Only the columns inside the clip (the scrolling body's view) are drawn.
  ui::Rectanglei clip = manager->GetScissorRegion();
  if (!clip.Valid()) {
    clip = ui::Rectanglei::FromSize(manager->GetViewport());
  }
  const float first = std::floor((static_cast<float>(clip.Left()) - origin.x) / column_px);
  const float last = std::ceil((static_cast<float>(clip.Right()) - origin.x) / column_px);
  if (last <= 0.f) {
    return;
  }
  const size_t begin = static_cast<size_t>(std::max(0.f, first));
  const size_t end = std::min(grid_->ColumnCount(), static_cast<size_t>(last));

  ShapeNew(begin, end, *manager);

  const ui::FontMetrics& metrics = fonts.GetFontMetrics(face);
  // The line box centred in the row, as the buttons' glyph was.
  const float baseline = (row_px - (metrics.ascent + metrics.descent)) * .5f + metrics.ascent;
  for (size_t column = begin; column < end; ++column) {
    for (size_t row = 0; row < EmojiKeyboardGrid::kRows; ++row) {
      const Shape& shape = ShapeOf(column, row, *manager);
      const ui::Vector2f at(
          std::round(origin.x + static_cast<float>(column) * column_px + (column_px - shape.width) * .5f),
          std::round(origin.y + static_cast<float>(row) * row_px + baseline));
      for (const auto& [geometry, texture] : shape.meshes) {
        geometry.Render(at, texture);
      }
    }
  }
}

void ElementEmojiGrid::ShapeNew(const size_t begin, const size_t end, ui::RenderManager& manager) {
  // An emoji the font has not drawn before goes into its textures, and the font makes them all again at its next
  // string, letting the old ones go: shapes made before that draw nothing (that frame showed a blank page). So the new
  // emoji are measured first, which puts them in; the font makes its textures once, and the shapes kept from before are
  // made again if it did.
  ui::FontEngineInterface& fonts = *ui::GetFontEngineInterface();
  const ui::ComputedValues& computed = GetComputedValues();
  const ui::TextShapingContext shaping{computed.language(), computed.direction(), computed.font_kerning(),
                                       computed.letter_spacing()};
  bool any = false;
  for (size_t column = begin; column < end; ++column) {
    for (size_t row = 0; row < EmojiKeyboardGrid::kRows; ++row) {
      if (shapes_[column * EmojiKeyboardGrid::kRows + row].made) {
        continue;
      }
      if (const std::string* glyph = grid_->At(column, row)) {
        (void)fonts.GetStringWidth(shaped_face_, *glyph, shaping);
        any = true;
      }
    }
  }
  if (!any) {
    return;
  }
  ui::TexturedMeshList none;
  (void)fonts.GenerateString(manager, shaped_face_, effects_, "", ui::Vector2f(0.f, 0.f), shaped_colour_,
                             computed.opacity(), shaping, none); // the font makes its textures now
  const int version = fonts.GetVersion(shaped_face_);
  if (version != shaped_version_) {
    const size_t places = shapes_.size();
    shapes_.clear(); // they point at the textures the font let go
    shapes_.resize(places);
    shaped_version_ = version;
  }
  for (size_t column = begin; column < end; ++column) {
    for (size_t row = 0; row < EmojiKeyboardGrid::kRows; ++row) {
      (void)ShapeOf(column, row, manager);
    }
  }
}

void ElementEmojiGrid::DropShapes() {
  shapes_.clear();
  shaped_face_ = 0;
  shaped_version_ = -1;
}

void ElementEmojiGrid::OnDpRatioChange() {
  ui::Element::OnDpRatioChange();
  DropShapes();
}

void ElementEmojiGrid::Release() {
  DropShapes();
  ui::Element::Release();
}

void RegisterEmojiGridElement() {
  static ui::ElementInstancerGeneric<ElementEmojiGrid> instancer;
  ui::Factory::RegisterElementInstancer("emoji-grid", &instancer);
}

} // namespace pp::dude::view
