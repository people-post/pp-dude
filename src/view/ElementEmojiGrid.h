#pragma once

#include "view/EmojiKeyboardGrid.h"

#include <ui/dom/Element.h>
#include <ui/paint/Geometry.h>
#include <ui/paint/Texture.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * The emoji keyboard's emoji (<emoji-grid>): one element that draws the grid itself, its columns side by side, a
 * column kColumnDp wide and the rows sharing its height. The emoji never change while it is up, so each is shaped
 * once, kept, and drawn where it goes; only the columns in view are drawn. A tap is found by column and row, so there
 * is no element per emoji: it opens, scrolls and jumps without building or laying out any.
 */
class ElementEmojiGrid : public ui::Element {
public:
  UI_RTTI_DefineWithParent(ElementEmojiGrid, ui::Element) explicit ElementEmojiGrid(const ui::String& tag);

  /** What it shows (nullptr: nothing). The element's width is the owner's: kColumnDp per column. */
  void SetGrid(std::shared_ptr<const EmojiKeyboardGrid> grid);
  const EmojiKeyboardGrid* Grid() const { return grid_.get(); }

  /** A place in the grid. */
  struct Place {
    size_t column = 0;
    size_t row = 0;
  };
  /** The place with an emoji at a point in the context (an event's mouse_x, mouse_y); none off the emoji. */
  std::optional<Place> PlaceAt(ui::Vector2f point);
  /** The emoji at a point in the context; nullptr off the emoji. */
  const std::string* GlyphAt(ui::Vector2f point);
  /** A place's top left in the context, and a place's size (px). */
  ui::Vector2f PlaceOrigin(Place place);
  ui::Vector2f PlaceSize();

protected:
  void OnRender() override;
  void OnDpRatioChange() override;
  void Release() override;

private:
  struct Shape {
    bool made = false;
    float width = 0.f;
    std::vector<std::pair<ui::Geometry, ui::Texture>> meshes;
  };
  float ColumnPx() const;
  Shape& ShapeOf(size_t column, size_t row, ui::RenderManager& manager);
  /** Shapes the emoji of columns [begin, end) not shaped yet, all against the font's textures as they end up. */
  void ShapeNew(size_t begin, size_t end, ui::RenderManager& manager);
  void DropShapes();

  std::shared_ptr<const EmojiKeyboardGrid> grid_;
  /** Per place (column * kRows + row), made on first sight. */
  std::vector<Shape> shapes_;
  ui::FontFaceHandle shaped_face_ = 0;
  int shaped_version_ = -1;
  ui::ColourbPremultiplied shaped_colour_;
  ui::FontEffectsHandle effects_ = 0;
};

void RegisterEmojiGridElement();

} // namespace pp::dude::view
