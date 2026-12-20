#include "view/picture/ElementPictureViewer.h"

#include <ui/dom/Context.h>
#include <ui/dom/ElementInstancer.h>
#include <ui/dom/ElementUtilities.h>
#include <ui/dom/Factory.h>
#include <ui/paint/RenderManager.h>

#include <utility>
#include "view/types/Names.h"

namespace pp::dude::view {

ui::Mesh PictureViewerMesh(const PictureViewFrame::Rect& shown_dp, const float px_per_dp,
                           const ui::Vector2f centre_px) {
  ui::Mesh mesh;
  const ui::ColourbPremultiplied white(255, 255, 255, 255);
  const auto x0 = centre_px.x + static_cast<float>(shown_dp.x) * px_per_dp;
  const auto y0 = centre_px.y + static_cast<float>(shown_dp.y) * px_per_dp;
  const auto x1 = x0 + static_cast<float>(shown_dp.width) * px_per_dp;
  const auto y1 = y0 + static_cast<float>(shown_dp.height) * px_per_dp;
  const ui::Vector2f corners[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
  const ui::Vector2f tex[4] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
  for (int i = 0; i < 4; ++i) {
    ui::Vertex v;
    v.position = corners[i];
    v.colour = white;
    v.tex_coord = tex[i];
    mesh.vertices.push_back(v);
  }
  mesh.indices = {0, 1, 2, 0, 2, 3};
  return mesh;
}

ElementPictureViewer::ElementPictureViewer(const ui::String& tag) : ui::Element(tag) {}

void ElementPictureViewer::SetImage(const int width, const int height,
                                    std::shared_ptr<const std::vector<uint8_t>> rgba) {
  if (width <= 0 || height <= 0 || !rgba || rgba->size() != static_cast<size_t>(width) * height * 4) {
    return;
  }
  width_ = width;
  height_ = height;
  pending_ = std::move(rgba);
  texture_.Release(); // a second picture replaces the first
}

void ElementPictureViewer::SetView(const PictureViewFrame::Rect& shown_dp) {
  shown_ = shown_dp;
  has_view_ = true;
}

void ElementPictureViewer::OnRender() {
  auto* manager = GetRenderManager();
  ui::Context* context = GetContext();
  if (!manager || !context || width_ <= 0 || height_ <= 0 || !has_view_) {
    return;
  }
  if (pending_) {
    // The callback keeps the shared pixels while the texture lives (a lost GPU context makes it again from them).
    texture_ = manager->MakeCallbackTexture([pixels = std::move(pending_), dimensions = ui::Vector2i(width_, height_)](
                                                const ui::CallbackTextureInterface& target) {
      return target.GenerateTexture({pixels->data(), pixels->size()}, dimensions);
    });
    pending_.reset();
  }
  const ui::Vector2f box = GetBox().GetSize(ui::BoxArea::Content);
  if (box.x <= 0 || box.y <= 0) {
    return;
  }
  // A custom element's geometry is not clipped by an `overflow: hidden` ancestor unless that ancestor's own content
  // overflows (ElementUtilities::GetClippingRegion); a zoomed picture reaches past the box. Clip to this element's own
  // box (and every clipping ancestor) before drawing.
  ui::ElementUtilities::SetClippingRegion(this, true);
  const float ratio = context->GetDensityIndependentPixelRatio();
  image_ = manager->MakeGeometry(PictureViewerMesh(shown_, ratio, {box.x * .5f, box.y * .5f}));
  image_.Render(GetAbsoluteOffset(ui::BoxArea::Content), texture_);
}

// Drop the GPU resources before the render manager can go away, rather than at member destruction.
void ElementPictureViewer::Release() {
  image_.Release();
  texture_.Release();
  pending_.reset();
  width_ = 0;
  height_ = 0;
  ui::Element::Release();
}

void RegisterPictureViewerElement() {
  static ui::ElementInstancerGeneric<ElementPictureViewer> instancer;
  ui::Factory::RegisterElementInstancer("picture-viewer", &instancer);
}

} // namespace pp::dude::view
