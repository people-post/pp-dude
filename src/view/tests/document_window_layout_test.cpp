// A long document on the real document page (views/document.rml on the real stylesheets): scrolled to the end again
// and again, the page draws a window of it, and the line the reader looks at stays where it was when a chunk above
// goes for its space or comes back.
#include "view/document/DocumentModel.h"
#include "view/shell/DataModelHost.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/layout/Box.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace pp::dude::view {
namespace {

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i& size, const ui::String&) override {
    size = {64, 64};
    return 2;
  }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

std::string Asset(const char* relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

class DocumentWindowLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    ASSERT_TRUE(
        ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", /*fallback_face=*/true));
    context = ui::CreateContext("document-window-test", {390, 844});
    ASSERT_NE(context, nullptr);
    ASSERT_TRUE(model.RegisterModel(context));
  }
  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext("document-window-test");
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  void Load() {
    // The view's words are not what is tested: its i18n keys are put in plainly.
    const std::string view = std::regex_replace(Asset("views/document.rml"), std::regex(R"(\{\{i18n:[^}]*\}\})"), "x");
    const std::string rml = "<rml><head><style>" + Asset("themes/components.rcss") + Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
                            "<div style=\"position: absolute; top: 0; left: 0; width: 390dp; height: 600dp;\">" +
                            view + "</div></body></rml>";
    ui::ElementDocument* document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
    context->Update();
    page = document->QuerySelector(".document-page");
    ASSERT_NE(page, nullptr);
  }

  /** The drawn blocks, top to bottom (not data-for's hidden template). */
  std::vector<ui::Element*> Blocks() const {
    std::vector<ui::Element*> blocks;
    for (int i = 0; i < page->GetNumChildren(); ++i) {
      ui::Element* child = page->GetChild(i);
      if (child->IsClassSet("document-block") && !child->HasAttribute("data-for")) {
        blocks.push_back(child);
      }
    }
    return blocks;
  }

  /** Where row `row` of the document shows, from the top of the page's viewport. */
  float OnScreen(const size_t row) {
    const std::vector<ui::Element*> blocks = Blocks();
    const size_t at = row - model.first_row();
    EXPECT_LT(at, blocks.size());
    return blocks[at]->GetAbsoluteOffset(ui::BoxArea::Border).y - page->GetAbsoluteOffset(ui::BoxArea::Padding).y;
  }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::Element* page = nullptr;
  DocumentModel model;
};

TEST_F(DocumentWindowLayoutTest, TheLineInViewStaysPutAsChunksGoAboveAndComeBack) {
  std::vector<DocumentModel::Row> rows;
  for (int i = 0; i < 500; ++i) {
    // Some rows wrap onto two lines, so blocks are not all one height.
    rows.push_back({"lines", "", ("page " + std::to_string(i) + (i % 3 == 0 ? std::string(80, 'w') : "")).c_str()});
  }
  model.Show(rows, "");
  Load();
  ASSERT_EQ(model.rows().size(), 100u);
  ASSERT_EQ(Blocks().size(), 100u);

  // Down to the end of what is drawn, again and again: each time the row at the top of the view stays where it was.
  bool dropped = false;
  for (int step = 0; step < 12 && model.first_row() + model.rows().size() < 500; ++step) {
    const size_t first = model.first_row();
    page->SetScrollTop(page->GetScrollHeight()); // the scroll event moves the window
    const std::vector<ui::Element*> blocks = Blocks();
    size_t shown = first;
    for (size_t i = 0; i < blocks.size(); ++i) {
      if (blocks[i]->GetAbsoluteOffset(ui::BoxArea::Border).y >= page->GetAbsoluteOffset(ui::BoxArea::Padding).y) {
        shown = first + i;
        break;
      }
    }
    const float before = blocks[shown - first]->GetAbsoluteOffset(ui::BoxArea::Border).y;
    context->Update();
    context->Update();
    ASSERT_EQ(Blocks().size(), model.rows().size());
    EXPECT_LE(model.rows().size(), 200u);
    EXPECT_NEAR(OnScreen(shown) + page->GetAbsoluteOffset(ui::BoxArea::Padding).y, before, 1.f) << "step " << step;
    dropped = dropped || model.first_row() > first;
  }
  EXPECT_TRUE(dropped);
  EXPECT_GT(model.first_row(), 0u);

  // Back up to the top: the chunks above come back in the place of their space, the view still not moving.
  for (int step = 0; step < 12 && model.first_row() > 0; ++step) {
    const size_t first_block = model.first_row();
    // The first drawn row 10px under the top of the view: the scroll event draws the chunk above.
    page->SetScrollTop(std::max(0.f, OnScreen(first_block) + page->GetScrollTop() - 10.f));
    // The window has moved; the page still shows the old one until the next update, with that row first.
    ASSERT_LT(model.first_row(), first_block);
    const float before =
        Blocks().front()->GetAbsoluteOffset(ui::BoxArea::Border).y - page->GetAbsoluteOffset(ui::BoxArea::Padding).y;
    context->Update();
    context->Update();
    EXPECT_NEAR(OnScreen(first_block), before, 1.f) << "up step " << step;
  }
  EXPECT_EQ(model.first_row(), 0u);
  EXPECT_EQ(model.top_space(), "0.00px");
}

} // namespace
} // namespace pp::dude::view
