#pragma once

#include "view/picture/PictureViewFrame.h"

#include <ui/base/Types.h>
#include <ui/dom/Element.h>
#include <ui/paint/CallbackTexture.h>
#include <ui/paint/Geometry.h>
#include <ui/paint/Mesh.h>

#include <cstdint>
#include <memory>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/** The picture as one textured quad: `shown_dp` (PictureViewFrame::Shown, dp from the box's centre) at `centre_px`. */
ui::Mesh PictureViewerMesh(const PictureViewFrame::Rect& shown_dp, float px_per_dp, ui::Vector2f centre_px);

/**
 * The picture viewer's picture: draws the decoded copy as one textured quad where PictureViewFrame puts it, clipped to
 * its own box. The pixels are shared with the page (never copied); they and the GPU texture die with the element. The
 * page feeds it; it keeps no state about gestures.
 */
class ElementPictureViewer : public ui::Element {
public:
  UI_RTTI_DefineWithParent(ElementPictureViewer, ui::Element) explicit ElementPictureViewer(const ui::String& tag);

  /** The copy to draw (premultiplied RGBA, `width` x `height`); the texture is made at the next render. */
  void SetImage(int width, int height, std::shared_ptr<const std::vector<uint8_t>> rgba);
  /** Where the picture is on screen (dp from the element's centre). */
  void SetView(const PictureViewFrame::Rect& shown_dp);
  bool HasImage() const { return width_ > 0; }

protected:
  void OnRender() override;
  void Release() override;

private:
  int width_ = 0;
  int height_ = 0;
  std::shared_ptr<const std::vector<uint8_t>> pending_;
  ui::CallbackTexture texture_;
  PictureViewFrame::Rect shown_;
  bool has_view_ = false;
  ui::Geometry image_;
};

void RegisterPictureViewerElement();

} // namespace pp::dude::view
