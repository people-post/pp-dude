// Me > My profile, the share block under the QR code (Copy ID / Share): on a phone each button shows its icon AND its
// word, and the page leaves room under the last button so the tab bar does not cover it. The real block of
// settings_section_profile.rml on the real stylesheets (the data bindings stripped: this checks the layout).
#include "foundation/i18n/LocalizationService.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>

namespace pbr {
namespace {

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i& size, const ui::String&) override {
    size = {20, 20};
    return 2;
  }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

std::string ReadAsset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

class ProfileShareLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetRenderInterface(&render);
    ASSERT_TRUE(ui::Initialise());
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/LatoLatin-Regular.ttf", true));
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", true));
  }
  void TearDown() override {
    if (context) {
      ui::RemoveContext("profile-share-layout-test");
    }
    ui::Shutdown();
    ui::SetRenderInterface(nullptr);
  }

  /** The page's tail: the QR block with the two buttons, then what follows it on the page. */
  void Open(const int width, const int height) {
    context = ui::CreateContext("profile-share-layout-test", {width, height});
    ASSERT_NE(context, nullptr);
    const std::string rml = ReadAsset("views/settings_section_profile.rml");
    const size_t from = rml.find("<div class=\"group-card group-card--pad settings-phone-only me-profile-share\"");
    const size_t to = rml.find("<p class=\"text group-head settings-phone-only\">{{i18n:settings.profile.card_group}}");
    ASSERT_NE(from, std::string::npos);
    ASSERT_NE(to, std::string::npos);
    std::string block = rml.substr(from, to - from);
    block = std::regex_replace(block, std::regex("\\sdata-(if|rml|event-click)=\"[^\"]*\""), "");
    const std::string page =
        "<rml><head><style>" + ReadAsset("themes/components.rcss") + ReadAsset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0; font-family: LatoLatin; font-size: 15dp;\">"
        "<div class=\"shell-layer shell-layer-base shell-layer-compact\" style=\"position: absolute; top: 0; left: 0; "
        "width: " +
        std::to_string(width) + "dp; height: " + std::to_string(height) +
        "dp;\">"
        "<div class=\"settings-section settings-section--grouped settings-mock stack\">" +
        LocalizationService::Instance().LocalizeText(block) + "</div></div></body></rml>";
    document = context->LoadDocumentFromMemory(page);
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
    context->Update();
  }
  ui::ElementList All(const std::string& selector) {
    ui::ElementList found;
    document->QuerySelectorAll(found, selector);
    return found;
  }

  NullRender render;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
};

TEST_F(ProfileShareLayoutTest, EachButtonShowsItsWordNextToItsIconAndTheBlockEndsClearOfTheTabBar) {
  Open(390, 844);
  const ui::ElementList buttons = All(".me-profile-share-actions .btn");
  ASSERT_EQ(buttons.size(), 2u);
  for (ui::Element* button : buttons) {
    const std::string text = button->GetInnerRML().c_str();
    EXPECT_TRUE(text.find("Copy account ID") != std::string::npos || text.find("Share") != std::string::npos) << text;
    EXPECT_GE(button->GetBox().GetSize(ui::BoxArea::Border).y, 44.f);
    // The word is an element of its own, drawn next to the icon inside the button.
    const ui::ElementList label = [&] {
      ui::ElementList found;
      button->GetElementsByTagName(found, "span");
      return found;
    }();
    ASSERT_EQ(label.size(), 1u) << text;
    EXPECT_GT(label[0]->GetBox().GetSize(ui::BoxArea::Border).x, 30.f) << "the word has room: " << text;
    EXPECT_GT(label[0]->GetBox().GetSize(ui::BoxArea::Border).y, 8.f);
    const ui::Vector2f at = button->GetAbsoluteOffset(ui::BoxArea::Border);
    const ui::Vector2f word_at = label[0]->GetAbsoluteOffset(ui::BoxArea::Border);
    EXPECT_GE(word_at.x, at.x);
    EXPECT_LE(word_at.x + label[0]->GetBox().GetSize(ui::BoxArea::Border).x,
              at.x + button->GetBox().GetSize(ui::BoxArea::Border).x);
  }
  // The two buttons are in the card, one under the other or side by side, never past the screen.
  for (ui::Element* button : buttons) {
    const ui::Vector2f at = button->GetAbsoluteOffset(ui::BoxArea::Border);
    EXPECT_LE(at.x + button->GetBox().GetSize(ui::BoxArea::Border).x, 390.f);
  }
  ui::Element* card = All(".me-profile-share")[0];
  EXPECT_FLOAT_EQ(card->GetBox().GetEdge(ui::BoxArea::Margin, ui::BoxEdge::Bottom), 20.f)
      << "20dp of air under the block";
  std::cout << "[measured] button widths " << buttons[0]->GetBox().GetSize(ui::BoxArea::Border).x << ", "
            << buttons[1]->GetBox().GetSize(ui::BoxArea::Border).x << " heights "
            << buttons[0]->GetBox().GetSize(ui::BoxArea::Border).y << ", "
            << buttons[1]->GetBox().GetSize(ui::BoxArea::Border).y << "\n";
}

} // namespace
} // namespace pbr
