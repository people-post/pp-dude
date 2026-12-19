// The document page (views/document.rml over DocumentModel, model "document"): one paragraph a block, its kind as its
// class, laid out with the real stylesheets on a phone's pushed page: headings larger and bold, code and plain-text
// lines keeping their breaks, a list item's marker hanging in the margin, the note only when there are no blocks.
#include "view/ViewCatalog.h"
#include "view/document/DocumentModel.h"
#include "view/shell/DataModelHost.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

using pp::dude::view::DocumentModel;

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

std::string Asset(const std::string& relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

constexpr const char* kContext = "document-page-test";

class DocumentPageTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/LatoLatin-Regular.ttf"));
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", true));
    context_ = ui::CreateContext(kContext, {390, 800});
    ASSERT_NE(context_, nullptr);
    context_->ActivateTheme("light", true);
    ASSERT_TRUE(model_.RegisterModel(context_));
  }

  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext(kContext);
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  /** The page as a phone pushes it: its view in a pushed page of the compact layer, with the real stylesheets. */
  void Load() {
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0; font-family: LatoLatin; font-size: 15dp;\">"
        "<div class=\"shell-layer shell-layer-transient shell-layer-compact\" style=\"position: absolute; top: 0; "
        "left: 0; width: 390dp; height: 800dp;\"><div class=\"shell-pane shell-pane-transient\" style=\"height: "
        "800dp;\">" +
        ViewCatalog::LoadBody("document") + "</div></div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    context_->Update();
  }

  ui::ElementList All(const char* cls) {
    ui::ElementList found;
    document_->GetElementsByClassName(found, cls);
    return found;
  }

  /** The ones drawn: data-for keeps its hidden template, and data-if its hidden elements, in the document. */
  ui::ElementList Shown(const char* cls) {
    ui::ElementList shown;
    for (ui::Element* element : All(cls)) {
      if (Shown(element)) {
        shown.push_back(element);
      }
    }
    return shown;
  }

  static bool Shown(ui::Element* element) { return element->GetComputedValues().display() != ui::Style::Display::None; }

  NullRender renderer_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  DocumentModel model_;
};

TEST_F(DocumentPageTest, EachBlockHasTheLookOfItsKind) {
  model_.Show({{"h1", "", "Title"},
               {"p", "", "A paragraph of prose."},
               {"item", "\xE2\x80\xA2", "an item"},
               {"code", "", "keep\n  these lines"},
               {"lines", "", "plain\ntext"},
               {"quote", "", "quoted"},
               {"rule", "", ""}},
              "unused");
  Load();
  const ui::ElementList blocks = Shown("document-block");
  ASSERT_EQ(blocks.size(), 7u);
  EXPECT_TRUE(blocks[0]->IsClassSet("document-block--h1"));
  EXPECT_FLOAT_EQ(blocks[0]->GetComputedValues().font_size(), 22.f);
  EXPECT_EQ(blocks[0]->GetComputedValues().font_weight(), ui::Style::FontWeight::Bold);
  EXPECT_FLOAT_EQ(blocks[1]->GetComputedValues().font_size(), 15.f);
  EXPECT_TRUE(blocks[2]->IsClassSet("document-block--item"));
  EXPECT_TRUE(blocks[3]->IsClassSet("document-block--code"));
  EXPECT_EQ(blocks[3]->GetComputedValues().white_space(), ui::Style::WhiteSpace::Prewrap) << "its breaks kept";
  EXPECT_EQ(blocks[4]->GetComputedValues().white_space(), ui::Style::WhiteSpace::Prewrap);
  EXPECT_EQ(blocks[1]->GetComputedValues().white_space(), ui::Style::WhiteSpace::Normal) << "prose wraps";
  EXPECT_TRUE(blocks[5]->IsClassSet("document-block--quote"));
  EXPECT_TRUE(blocks[6]->IsClassSet("document-block--rule"));
  EXPECT_GT(blocks[3]->GetComputedValues().background_color().alpha, 0) << "code on a fill";

  // The item's marker hangs left of its text, inside the page.
  ui::ElementList markers = All("document-marker");
  ui::Element* marker = nullptr;
  for (ui::Element* candidate : markers) {
    if (Shown(candidate)) {
      EXPECT_EQ(marker, nullptr) << "one marker: the item's";
      marker = candidate;
    }
  }
  ASSERT_NE(marker, nullptr);
  EXPECT_LT(marker->GetAbsoluteOffset(ui::BoxArea::Border).x,
            blocks[2]->GetAbsoluteOffset(ui::BoxArea::Content).x + 0.5f);
  EXPECT_GE(marker->GetAbsoluteOffset(ui::BoxArea::Border).x, blocks[2]->GetAbsoluteOffset(ui::BoxArea::Border).x);

  ui::ElementList notes = All("document-note");
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_FALSE(Shown(notes[0])) << "blocks to show: no note";
}

TEST_F(DocumentPageTest, WithNoBlocksTheNoteSaysWhy) {
  model_.Show({}, "There is nothing to show in this file.");
  Load();
  EXPECT_TRUE(Shown("document-block").empty());
  ui::ElementList notes = All("document-note");
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_TRUE(Shown(notes[0]));
  EXPECT_EQ(std::string(notes[0]->GetInnerRML().c_str()), "There is nothing to show in this file.");
}

TEST_F(DocumentPageTest, ThePageScrollsUnderThePhonesBar) {
  model_.Show({{"p", "", "text"}}, "");
  Load();
  ui::ElementList pages = All("document-page");
  ASSERT_EQ(pages.size(), 1u);
  EXPECT_TRUE(pages[0]->IsClassSet("nav-bar-scroll")) << "the stack bar frosts once it scrolls";
  EXPECT_FLOAT_EQ(pages[0]->GetComputedValues().padding_top().value, 56.f) << "its first line clear of the bar";
}

} // namespace
} // namespace pbr
