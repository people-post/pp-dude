// Use the actual profile row and fonts: keep both retained ends visible on narrow phones.
#include "i18n/LocalizationService.h"
#include "present/settings/ProfileSettingsSection.h"

#include <ui/core/Core.h>
#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

class AccountIdRender : public ui::RenderInterface {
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

std::string AccountAsset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
  std::stringstream out;
  out << in.rdbuf();
  return out.str();
}

class ProfileAccountIdLayoutTest : public ::testing::TestWithParam<int> {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ASSERT_TRUE(ui::Initialise());
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/LatoLatin-Regular.ttf"));
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    context_ = ui::CreateContext("profile-account-id-test", {GetParam(), 720});
    ASSERT_NE(context_, nullptr);
    auto model = context_->CreateDataModel("account");
    ASSERT_TRUE(static_cast<bool>(model));
    model.Bind("profile_account_id", &account_id_);
    model.Bind("profile_account_id_display", &display_);
    const std::string rml = AccountAsset("views/settings_section_profile.rml");
    const size_t from =
        rml.find("<div class=\"group-card settings-phone-only\">", rml.find("settings.profile.account_group"));
    const size_t to =
        rml.find("<p class=\"text group-head settings-phone-only\">{{i18n:settings.profile.card_group}}", from);
    ASSERT_NE(from, std::string::npos);
    ASSERT_NE(to, std::string::npos);
    const std::string page = "<rml><head><style>" + AccountAsset("themes/components.rcss") +
                             "</style></head><body style=\"margin: 0; padding: 0; font-family: LatoLatin;\">"
                             "<div class=\"shell-layer shell-layer-compact\" data-model=\"account\" "
                             "style=\"position: absolute; left: 0; top: 0; width: " +
                             std::to_string(GetParam()) +
                             "dp; height: 720dp;\">"
                             "<div class=\"settings-section settings-section--grouped settings-mock stack\">" +
                             LocalizationService::Instance().LocalizeText(rml.substr(from, to - from)) +
                             "</div></div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(page);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
  }
  void TearDown() override {
    if (context_) {
      ui::RemoveContext("profile-account-id-test");
    }
    ui::Shutdown();
    ui::SetRenderInterface(nullptr);
  }

  AccountIdRender renderer_;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  ui::String account_id_ = "account:ABCDEFGHIJKLmiddle-part0123456789";
  ui::String display_ = ProfileAccountIdToShow(account_id_.c_str()).c_str();
};

TEST_P(ProfileAccountIdLayoutTest, BothEndsFitWithoutClippingOrASecondEllipsis) {
  ui::Element* value = document_->QuerySelector(".profile-account-id");
  ui::Element* card = document_->QuerySelector(".group-card");
  ASSERT_NE(value, nullptr);
  ASSERT_NE(card, nullptr);
  ASSERT_GT(card->GetClientWidth(), GetParam() / 2.f);
  EXPECT_EQ(value->GetInnerRML(), "account:ABCDEF…456789");
  EXPECT_LE(value->GetScrollWidth(), value->GetClientWidth() + 1.f);
  EXPECT_LE(value->GetAbsoluteOffset(ui::BoxArea::Border).x + value->GetBox().GetSize(ui::BoxArea::Border).x,
            GetParam());
  EXPECT_LE(value->GetAbsoluteOffset(ui::BoxArea::Border).y + value->GetBox().GetSize(ui::BoxArea::Border).y,
            card->GetAbsoluteOffset(ui::BoxArea::Border).y + card->GetBox().GetSize(ui::BoxArea::Border).y);
  EXPECT_GE(value->GetClientHeight(), 20.f);
}

INSTANTIATE_TEST_SUITE_P(Phones, ProfileAccountIdLayoutTest, ::testing::Values(320, 390, 414));

} // namespace
} // namespace pp::dude::present
