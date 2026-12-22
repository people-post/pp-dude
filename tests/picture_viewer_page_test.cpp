// The picture viewer page (projects/in-app-reader ir3): its markup and registration, opening, replacing and closing
// (who is told), the picture drawn clipped from shared pixels, the note when there are none, double taps through SDL
// events, and the phone layout.
#include "i18n/LocalizationService.h"
#include "present/touch/SurfaceTouchSdl.h"
#include "view/ViewCatalog.h"
#include "view/picture/ElementPictureViewer.h"
#include "view/picture/PictureViewerPage.h"
#include "view/shell/ShellSwipeBackGesture.h"
#include "view/shell/DataModelHost.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

namespace pbr {
namespace {

std::string ReadAll(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str(); // a Windows checkout has CRLF line ends (core.autocrlf)
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

std::string ReadView() {
  return ReadAll(std::string(PP_BROWSER_ASSETS_DIR) + "/views/picture_viewer.rml");
}

TEST(PictureViewerMarkupTest, TheBarHasCloseTheTitleOpenAndShareAndTheStageThePictureOrTheNote) {
  const std::string rml = ReadView();
  ASSERT_FALSE(rml.empty());
  EXPECT_NE(rml.find("data-model=\"picture_viewer\""), std::string::npos);
  const size_t close = rml.find("data-event-click=\"pv_close()\"");
  const size_t title = rml.find("{{pv_title}}");
  const size_t open = rml.find("data-event-click=\"pv_open_elsewhere()\"");
  const size_t share = rml.find("data-event-click=\"pv_share()\"");
  for (const size_t at : {close, title, open, share}) {
    ASSERT_NE(at, std::string::npos);
  }
  EXPECT_LT(close, title);
  EXPECT_LT(title, open);
  EXPECT_LT(open, share);
  EXPECT_NE(rml.find("data-if=\"pv_can_open\""), std::string::npos);
  EXPECT_NE(rml.find("data-if=\"pv_can_share\""), std::string::npos);
  for (const char* key : {"{{i18n:common.close}}", "{{i18n:document.open_elsewhere}}", "{{i18n:common.share}}"}) {
    EXPECT_NE(rml.find(key), std::string::npos) << key;
  }
  EXPECT_NE(rml.find("<picture-viewer id=\"picture-viewer-surface\""), std::string::npos);
  EXPECT_NE(rml.find("{{pv_note}}"), std::string::npos);
  EXPECT_EQ(ViewCatalog::ResolvePath("picture_viewer"), "views/picture_viewer.rml");
}

// Records the textured draws, whether a scissor region was on, and the textures made and released.
class ViewerRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex> vertices, ui::Span<const int>) override {
    last_vertices.assign(vertices.begin(), vertices.end());
    return ++geometry_id;
  }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle texture) override {
    if (texture) {
      ++textured_draws;
      textured_draws_clipped += scissor ? 1 : 0;
      last_scissor = region;
    }
  }
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return ++generated; }
  void ReleaseTexture(ui::TextureHandle) override { ++released; }
  void EnableScissorRegion(bool enable) override { scissor = enable; }
  void SetScissorRegion(ui::Rectanglei r) override { region = r; }
  uintptr_t geometry_id = 0;
  uintptr_t generated = 0;
  int released = 0;
  int textured_draws = 0;
  int textured_draws_clipped = 0;
  bool scissor = false;
  ui::Rectanglei region;
  ui::Rectanglei last_scissor;
  std::vector<ui::Vertex> last_vertices;
};

PictureViewerPicture Picture(const int width, const int height) {
  PictureViewerPicture picture;
  picture.title = "holiday.jpg";
  picture.width = width;
  picture.height = height;
  picture.full_width = width * 2;
  picture.full_height = height * 2;
  picture.rgba = std::make_shared<const std::vector<uint8_t>>(static_cast<size_t>(width) * height * 4, 255);
  return picture;
}

// A 390 x 844 phone with a 47dp top and 34dp bottom inset; the view mounted as the shell's phone full-screen layer
// would (ShellLayoutRml::Overlays + ApplySafeAreaLayout).
constexpr float kTop = 47.f;
constexpr float kBottom = 34.f;

class PictureViewerPageTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    RegisterPictureViewerElement();
    context = ui::CreateContext("picture-viewer-test", {390, 844});
    ASSERT_NE(context, nullptr);
    ShellNavigationPorts navigation;
    navigation.push_layer = [this](const PaneSpec& spec) {
      pushed.push_back(spec);
      return 5;
    };
    navigation.close_layer = [this](const int layer) { closed.push_back(layer); };
    page.BindShellNavigation(std::move(navigation));
    FlowCoordinatorPorts flow;
    flow.begin_modal = [this](int, std::function<bool()>, std::function<void()> on_cancel) {
      cancel_modal = std::move(on_cancel);
    };
    flow.end_modal = [this]() { ++modal_ends; };
    page.BindFlowCoordinator(std::move(flow));
    ASSERT_TRUE(page.RegisterModel(context));
  }
  void TearDown() override {
    page.Close();
    if (document) {
      document->Close();
      context->Update();
    }
    DataModelHost::Instance().Clear();
    ui::RemoveContext("picture-viewer-test");
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  // The view in the phone's full-screen layer (what the shell mounts for the layer push_layer made).
  ui::ElementDocument* Mount() {
    const std::string view = LocalizationService::Instance().LocalizeText(ReadView());
    const std::string rml =
        "<rml><head><style>" + ReadAll(std::string(PP_BROWSER_ASSETS_DIR) + "/themes/components.rcss") +
        ReadAll(std::string(PP_BROWSER_ASSETS_DIR) + "/themes/colors-light.rcss") +
        "body { width: 390px; height: 844px; }</style></head><body>"
        "<div id=\"shell-root\" style=\"position:absolute; top:47dp; left:0; right:0; bottom:0;\">"
        "<div class=\"shell-layer shell-layer-overlay shell-layer-full-screen\" style=\"top:-47dp\">"
        "<div class=\"shell-overlay-body shell-layer-compact\" style=\"padding-top:47dp; padding-bottom:34dp\">" +
        view + "</div></div></div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    EXPECT_NE(document, nullptr);
    if (document) {
      document->Show();
      Frame();
    }
    return document;
  }
  void Frame() {
    page.Tick();
    context->Update();
    context->Render();
    page.NotifyFrameEnd();
  }
  ui::Element* First(const char* cls) {
    ui::ElementList found;
    document->GetElementsByClassName(found, cls);
    return found.empty() ? nullptr : found.front();
  }
  std::vector<ui::Element*> Buttons() {
    ui::ElementList found;
    document->GetElementsByClassName(found, "picture-viewer-btn");
    return {found.begin(), found.end()};
  }
  bool TapReaches(ui::Element* e) {
    const ui::Vector2f at = e->GetAbsoluteOffset(ui::BoxArea::Border) + e->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    for (ui::Element* hit = context->GetElementAtPoint(at); hit; hit = hit->GetParentNode()) {
      if (hit == e) {
        return true;
      }
    }
    return false;
  }

  ViewerRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  PictureViewerPage page;
  std::vector<PaneSpec> pushed;
  std::vector<int> closed;
  std::function<void()> cancel_modal;
  int modal_ends = 0;
};

TEST_F(PictureViewerPageTest, OpenPushesOneFullScreenLayerAndASecondOpenReplacesThePictureInPlace) {
  int first_dismissed = 0;
  ASSERT_TRUE(page.Open(Picture(40, 20), {.dismissed = [&first_dismissed]() { ++first_dismissed; }}));
  ASSERT_EQ(pushed.size(), 1u);
  EXPECT_EQ(pushed[0].key, "picture_viewer");
  EXPECT_EQ(pushed[0].rml_path, "picture_viewer");
  EXPECT_TRUE(pushed[0].full_screen);
  ASSERT_TRUE(page.frame().has_value());
  ASSERT_TRUE(page.Open(Picture(10, 30), {}));
  EXPECT_EQ(pushed.size(), 1u) << "the same layer";
  EXPECT_TRUE(closed.empty());
  EXPECT_EQ(first_dismissed, 0) << "the first owner is not told it was replaced";
  ASSERT_NE(Mount(), nullptr);
  EXPECT_LT(page.frame()->Shown().width, page.frame()->Shown().height) << "the second, tall picture";
}

TEST_F(PictureViewerPageTest, CloseIsSilentTheCloseButtonAndTheBackKeyTellTheOwner) {
  int dismissed = 0;
  const auto told = [&dismissed]() { ++dismissed; };
  ASSERT_TRUE(page.Open(Picture(40, 20), {.dismissed = told}));
  page.Close();
  EXPECT_FALSE(page.IsOpen());
  EXPECT_EQ(closed, std::vector<int>{5});
  EXPECT_EQ(modal_ends, 1);
  EXPECT_EQ(dismissed, 0);

  ASSERT_TRUE(page.Open(Picture(40, 20), {.dismissed = told}));
  ASSERT_NE(Mount(), nullptr);
  std::vector<ui::Element*> buttons = Buttons();
  ASSERT_FALSE(buttons.empty());
  buttons.front()->Click(); // the close button, first in the bar
  EXPECT_FALSE(page.IsOpen());
  EXPECT_EQ(closed, (std::vector<int>{5, 5}));
  EXPECT_EQ(dismissed, 1);

  ASSERT_TRUE(page.Open(Picture(40, 20), {.dismissed = told}));
  ASSERT_TRUE(cancel_modal);
  cancel_modal(); // the back key or a swipe: the shell closed the layer itself
  EXPECT_FALSE(page.IsOpen());
  EXPECT_EQ(closed.size(), 2u) << "the page does not close the shell's layer again";
  EXPECT_EQ(dismissed, 2);
}

TEST_F(PictureViewerPageTest, OpenAndShareAreShownOnlyWithTheirActionsAndShareGetsItsButtonsCentre) {
  int opened = 0;
  ui::Vector2i anchor(-1, -1);
  ASSERT_TRUE(page.Open(Picture(40, 20), {}));
  ASSERT_NE(Mount(), nullptr);
  std::vector<ui::Element*> buttons = Buttons();
  ASSERT_EQ(buttons.size(), 3u);
  EXPECT_TRUE(buttons[0]->IsVisible(true));
  EXPECT_FALSE(buttons[1]->IsVisible(true));
  EXPECT_FALSE(buttons[2]->IsVisible(true));

  ASSERT_TRUE(page.Open(Picture(40, 20), {.open_elsewhere = [&opened]() { ++opened; },
                                          .share = [&anchor](const ui::Vector2i at) { anchor = at; }}));
  Frame();
  ASSERT_TRUE(buttons[1]->IsVisible(true));
  ASSERT_TRUE(buttons[2]->IsVisible(true));
  buttons[1]->Click();
  EXPECT_EQ(opened, 1);
  buttons[2]->Click();
  const ui::Vector2f at = buttons[2]->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = buttons[2]->GetBox().GetSize(ui::BoxArea::Border);
  EXPECT_NEAR(anchor.x, at.x + size.x / 2, 1.0);
  EXPECT_NEAR(anchor.y, at.y + size.y / 2, 1.0);
}

// The element sets its own clip (an `overflow: hidden` stage does not clip a custom element's geometry); the pixels
// are shared with the page, never copied, and gone once the page is closed and the layer's document with it.
TEST_F(PictureViewerPageTest, ThePictureIsDrawnFittedAndClippedFromSharedPixelsThatGoWithThePage) {
  PictureViewerPicture picture = Picture(40, 20);
  const std::weak_ptr<const std::vector<uint8_t>> pixels = picture.rgba;
  ASSERT_TRUE(page.Open(std::move(picture), {}));
  ASSERT_NE(Mount(), nullptr);
  Frame();
  ASSERT_GT(renderer.textured_draws, 0);
  EXPECT_EQ(renderer.textured_draws_clipped, renderer.textured_draws);
  ui::Element* surface = document->GetElementById("picture-viewer-surface");
  ASSERT_NE(surface, nullptr);
  const ui::Vector2f box = surface->GetBox().GetSize(ui::BoxArea::Content);
  EXPECT_EQ(renderer.last_scissor.Width(), static_cast<int>(box.x));
  EXPECT_EQ(renderer.last_scissor.Height(), static_cast<int>(box.y));
  // Fitted to the 390 px width, centred in the stage: a 390 x 195 px quad.
  ASSERT_EQ(renderer.last_vertices.size(), 4u);
  EXPECT_NEAR(renderer.last_vertices[1].position.x - renderer.last_vertices[0].position.x, 390.f, 0.5f);
  EXPECT_NEAR(renderer.last_vertices[2].position.y - renderer.last_vertices[1].position.y, 195.f, 0.5f);
  EXPECT_NEAR(renderer.last_vertices[0].position.y, (box.y - 195.f) / 2, 0.5f);
  EXPECT_EQ(renderer.generated, 1u);

  page.Close();
  document->Close();
  context->Update();
  document = nullptr;
  EXPECT_TRUE(pixels.expired());
  EXPECT_GE(renderer.released, 1);
}

TEST_F(PictureViewerPageTest, WithNoPixelsTheNoteIsShownAndFingersPassToTheButtons) {
  PictureViewerPicture none;
  none.title = "big.png";
  none.note = "Too large to show here.";
  ASSERT_TRUE(page.Open(std::move(none), {}));
  ASSERT_NE(Mount(), nullptr);
  EXPECT_FALSE(page.frame().has_value());
  ui::Element* note = First("picture-viewer-note");
  ASSERT_NE(note, nullptr);
  EXPECT_TRUE(note->IsVisible(true));
  EXPECT_EQ(note->GetInnerRML(), "Too large to show here.");
  EXPECT_FALSE(document->GetElementById("picture-viewer-surface")->IsVisible(true));
  EXPECT_EQ(renderer.textured_draws, 0);
  EXPECT_TRUE(page.touch().paused());
}

SDL_Event Finger(const Uint32 type, const uint64_t id, const float x_px, const float y_px, const uint64_t ms) {
  SDL_Event e;
  SDL_zero(e);
  e.type = type;
  e.tfinger.touchID = 77;
  e.tfinger.fingerID = id;
  e.tfinger.x = x_px / 390.f;
  e.tfinger.y = y_px / 844.f;
  e.tfinger.timestamp = ms * 1000000u;
  return e;
}

// Fingers are fed as SDL events (FeedSurfaceTouch, with SDL's ns timestamps): a double tap zooms in about the tap,
// a second one back to the whole picture; one finger then pans nothing at the fit.
TEST_F(PictureViewerPageTest, ADoubleTapFromSdlEventsZoomsInAboutTheTapAndBack) {
  ASSERT_TRUE(page.Open(Picture(40, 20), {}));
  ASSERT_NE(Mount(), nullptr);
  ui::Element* surface = document->GetElementById("picture-viewer-surface");
  ASSERT_NE(surface, nullptr);
  const ui::Vector2f at = surface->GetAbsoluteOffset(ui::BoxArea::Content);
  const ui::Vector2f size = surface->GetBox().GetSize(ui::BoxArea::Content);
  const float cx = at.x + size.x / 2;
  const float cy = at.y + size.y / 2;
  const auto feed = [this](const SDL_Event& e) {
    return FeedSurfaceTouch(page.touch(), e, page.CurrentTouchSpace(context));
  };
  const auto double_tap = [&](const float x, const float y, const uint64_t t) {
    for (const uint64_t start : {t, t + 150}) {
      EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, start, x, y, start)));
      EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_UP, start, x, y, start + 60)));
    }
    Frame();
  };
  double_tap(cx + 100, cy, 1000);
  EXPECT_DOUBLE_EQ(page.frame()->zoom(), PictureViewFrame::kDoubleTapZoom);
  const PictureViewFrame::Rect in = page.frame()->Shown();
  EXPECT_NEAR((100 - in.x) / in.width, (100 + 195) / 390.0, 1e-6) << "the tapped point stays under the finger";
  double_tap(cx, cy, 5000);
  EXPECT_DOUBLE_EQ(page.frame()->zoom(), 1.0);

  // Two taps too far apart in time are not one.
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 9, cx, cy, 9000)));
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_UP, 9, cx, cy, 9060)));
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 10, cx, cy, 9800)));
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_UP, 10, cx, cy, 9860)));
  Frame();
  EXPECT_DOUBLE_EQ(page.frame()->zoom(), 1.0);
  // A tap on the bar is not the picture's: the close button gets it.
  EXPECT_FALSE(feed(Finger(SDL_EVENT_FINGER_DOWN, 11, 30, kTop + 26, 12000)));
}

// On a phone the bar sits inside the top safe area, every button is a 44dp target that receives the tap, a long title
// is cut rather than pushing the buttons off, and the picture's element fills the rest down to the bottom inset.
TEST_F(PictureViewerPageTest, OnAPhoneTheBarIsInsideTheSafeAreaAndTheButtonsReceiveTheTaps) {
  PictureViewerPicture picture = Picture(40, 20);
  picture.title = std::string(200, 'W') + ".jpg";
  ASSERT_TRUE(page.Open(std::move(picture), {.open_elsewhere = []() {}, .share = [](ui::Vector2i) {}}));
  ASSERT_NE(Mount(), nullptr);
  ui::Element* bar = First("picture-viewer-bar");
  ui::Element* title = First("picture-viewer-title");
  ui::Element* stage = First("picture-viewer-stage");
  ui::Element* surface = document->GetElementById("picture-viewer-surface");
  for (ui::Element* e : {bar, title, stage, surface}) {
    ASSERT_NE(e, nullptr);
  }
  EXPECT_FLOAT_EQ(bar->GetAbsoluteOffset(ui::BoxArea::Border).y, kTop);
  for (ui::Element* button : Buttons()) {
    const ui::Vector2f size = button->GetBox().GetSize(ui::BoxArea::Border);
    EXPECT_GE(size.x, 44.f);
    EXPECT_GE(size.y, 44.f);
    EXPECT_LE(button->GetAbsoluteOffset(ui::BoxArea::Border).x + size.x, 390.f);
    EXPECT_TRUE(TapReaches(button));
  }
  EXPECT_LE(title->GetBox().GetSize(ui::BoxArea::Border).x, 390.f - 3 * 52.f);
  const float stage_bottom = stage->GetAbsoluteOffset(ui::BoxArea::Border).y + stage->GetBox().GetSize().y;
  EXPECT_FLOAT_EQ(stage_bottom, 844.f - kBottom);
  EXPECT_FLOAT_EQ(surface->GetBox().GetSize().x, 390.f);
}

// In the light theme too the bar's icons are white on the dark page (the phone's round buttons are in the label colour,
// black here, by a three-class rule the viewer's must beat).
TEST_F(PictureViewerPageTest, InTheLightThemeTheBarIconsAreWhite) {
  ASSERT_TRUE(page.Open(Picture(40, 20), {.open_elsewhere = []() {}, .share = [](ui::Vector2i) {}}));
  ASSERT_NE(Mount(), nullptr);
  const std::vector<ui::Element*> buttons = Buttons();
  ASSERT_EQ(buttons.size(), 3u);
  for (ui::Element* button : buttons) {
    ui::ElementList icons;
    button->GetElementsByTagName(icons, "svg");
    ASSERT_EQ(icons.size(), 1u);
    EXPECT_EQ(icons.front()->GetComputedValues().image_color(), ui::Colourb(255, 255, 255, 255));
  }
}

// One finger at the fit pulls the picture up or down: let go short of kPullClosesDp it springs back; past it the page
// closes and tells the owner, like the close button. A pinch below the fit springs back to it.
TEST_F(PictureViewerPageTest, APullFarEnoughClosesAndAShortPullOrASmallPinchSpringsBack) {
  int dismissed = 0;
  ASSERT_TRUE(page.Open(Picture(40, 20), {.dismissed = [&dismissed]() { ++dismissed; }}));
  ASSERT_NE(Mount(), nullptr);
  const auto feed = [this](const SDL_Event& e) {
    return FeedSurfaceTouch(page.touch(), e, page.CurrentTouchSpace(context));
  };
  const float cx = 195.f;
  const float cy = 400.f;
  const double fitted_y = page.frame()->Shown().y;
  const auto drag = [&](const uint64_t id, const float dy) {
    EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, id, cx, cy, id * 1000)));
    for (int i = 1; i <= 4; ++i) {
      feed(Finger(SDL_EVENT_FINGER_MOTION, id, cx, cy + dy * i / 4, id * 1000 + i * 16));
      Frame();
    }
    EXPECT_NEAR(page.frame()->Shown().y, fitted_y + dy, 1e-3) << "the picture follows the finger";
    feed(Finger(SDL_EVENT_FINGER_UP, id, cx, cy + dy, id * 1000 + 80));
    Frame();
  };
  const auto settle = [&]() {
    for (int i = 0; i < 400 && page.frame() && page.frame()->Loose(); ++i) {
      Frame();
    }
  };

  drag(1, 60.f);
  EXPECT_TRUE(page.IsOpen());
  settle();
  EXPECT_FALSE(page.frame()->Loose());
  EXPECT_DOUBLE_EQ(page.frame()->Shown().y, fitted_y) << "back in place";

  // Two fingers pinch in: below the fit while held, back to it once let go.
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 2, cx - 100, cy, 2000)));
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 3, cx + 100, cy, 2000)));
  for (int i = 1; i <= 4; ++i) {
    feed(Finger(SDL_EVENT_FINGER_MOTION, 2, cx - 100 + i * 15, cy, 2000 + i * 16));
    feed(Finger(SDL_EVENT_FINGER_MOTION, 3, cx + 100 - i * 15, cy, 2000 + i * 16));
    Frame();
  }
  EXPECT_LT(page.frame()->zoom(), 1.0) << "smaller than the fit while held";
  EXPECT_GE(page.frame()->zoom(), PictureViewFrame::kLeastHeldZoom);
  feed(Finger(SDL_EVENT_FINGER_UP, 2, cx - 40, cy, 2100));
  feed(Finger(SDL_EVENT_FINGER_UP, 3, cx + 40, cy, 2100));
  Frame();
  EXPECT_TRUE(page.IsOpen()) << "a pinch never closes";
  settle();
  EXPECT_DOUBLE_EQ(page.frame()->zoom(), 1.0);

  // A pinch that drifts down past kPullClosesDp while it shrinks the picture springs back too.
  const float drift = static_cast<float>(PictureViewFrame::kPullClosesDp) + 40.f;
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 5, cx - 100, cy, 3000)));
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 6, cx + 100, cy, 3000)));
  for (int i = 1; i <= 4; ++i) {
    feed(Finger(SDL_EVENT_FINGER_MOTION, 5, cx - 100 + i * 10, cy + drift * i / 4, 3000 + i * 16));
    feed(Finger(SDL_EVENT_FINGER_MOTION, 6, cx + 100 - i * 10, cy + drift * i / 4, 3000 + i * 16));
    Frame();
  }
  ASSERT_GE(page.frame()->pull(), PictureViewFrame::kPullClosesDp) << "the premise: pulled as far as a closing drag";
  feed(Finger(SDL_EVENT_FINGER_UP, 5, cx - 60, cy + drift, 3100));
  feed(Finger(SDL_EVENT_FINGER_UP, 6, cx + 60, cy + drift, 3100));
  Frame();
  EXPECT_TRUE(page.IsOpen()) << "a drifting pinch does not close";
  settle();
  EXPECT_FALSE(page.frame()->Loose());

  drag(4, -(PictureViewFrame::kPullClosesDp + 10));
  EXPECT_FALSE(page.IsOpen());
  EXPECT_EQ(closed, std::vector<int>{5});
  EXPECT_EQ(dismissed, 1);
}

// A finger down in the left edge strip is the shell's swipe back: the touch side passes it, and the mouse press the UI
// library makes of it does not drag the picture.
TEST_F(PictureViewerPageTest, TheLeftEdgeStripIsLeftToTheSwipeBack) {
  ASSERT_TRUE(page.Open(Picture(40, 20), {}));
  ASSERT_NE(Mount(), nullptr);
  const auto feed = [this](const SDL_Event& e) {
    return FeedSurfaceTouch(page.touch(), e, page.CurrentTouchSpace(context));
  };
  EXPECT_FALSE(feed(Finger(SDL_EVENT_FINGER_DOWN, 1, ShellSwipeBackGesture::kEdgeSwipeWidthDp - 4, 400, 1000)));
  const double fitted_y = page.frame()->Shown().y;
  ui::Touch touch;
  touch.identifier = 1;
  touch.position = ui::Vector2f(10, 400);
  context->ProcessTouchStart(ui::TouchList{touch}, 0);
  touch.position = ui::Vector2f(14, 520);
  context->ProcessTouchMove(ui::TouchList{touch}, 0);
  Frame();
  EXPECT_DOUBLE_EQ(page.frame()->Shown().y, fitted_y);
  context->ProcessTouchEnd(ui::TouchList{touch}, 0);
  Frame();
  EXPECT_TRUE(page.IsOpen());
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 2, ShellSwipeBackGesture::kEdgeSwipeWidthDp + 4, 400, 2000)));
}

// A dialog over the viewer ("Open in another app" asks in one) gets the fingers: the page lets go of the ones it was
// following and takes none until the dialog closes, so the dialog's buttons answer (as PictureViewerController feeds).
TEST_F(PictureViewerPageTest, WhileADialogCoversThePageItsFingersGoToTheDialog) {
  bool covered = false;
  page.BindCovered([&covered]() { return covered; });
  ASSERT_TRUE(page.Open(Picture(40, 20), {}));
  ASSERT_NE(Mount(), nullptr);
  const auto feed = [this](const SDL_Event& e) {
    return !page.YieldsFingers() && FeedSurfaceTouch(page.touch(), e, page.CurrentTouchSpace(context));
  };
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 1, 195, 400, 1000)));
  EXPECT_TRUE(page.touch().Tracking());

  covered = true;
  EXPECT_FALSE(feed(Finger(SDL_EVENT_FINGER_MOTION, 1, 195, 460, 1016))) << "the drag under the dialog ends";
  EXPECT_FALSE(page.touch().Tracking());
  EXPECT_FALSE(feed(Finger(SDL_EVENT_FINGER_DOWN, 2, 195, 400, 2000))) << "a tap on the dialog is the dialog's";
  EXPECT_FALSE(feed(Finger(SDL_EVENT_FINGER_UP, 2, 195, 400, 2060)));
  EXPECT_FALSE(page.touch().Tracking());

  covered = false;
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_DOWN, 3, 195, 400, 3000))) << "the picture's again once it closes";
  EXPECT_TRUE(feed(Finger(SDL_EVENT_FINGER_UP, 3, 195, 400, 3060)));
}
} // namespace
} // namespace pbr
