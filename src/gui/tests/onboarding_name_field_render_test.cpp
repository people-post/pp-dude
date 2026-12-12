// The account-setup Name page over the real onboarding.rml and the controller's real data model: typing in the name
// field, with no Enter, turns the Register button on after the first character, and tapping it registers the typed name;
// a registered name ends the wizard (the app opens), a failed one stays on the page with its message.
#include "common/runtime/AppRuntime.h"
#include "core/error/AppError.h"
#include "foundation/i18n/LocalizationService.h"
#include "gui/onboarding/OnboardingController.h"
#include "gui/shell/DataModelHost.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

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

class QuietSystem : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return 0.0; }
};

std::string View(const std::string& name) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views" / name);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return std::regex_replace(buffer.str(), std::regex(R"(\{\{i18n:[^}]*\}\})"), "");
}

constexpr const char* kContext = "onboarding-name-field-render-test";

class OnboardingNameFieldRenderTest : public ::testing::Test {
protected:
  void SetUp() override {
    OnboardingController::InstallInstance(controller_);
    AppRuntime::Initialize(AppRuntimeConfig{});
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetRenderInterface(&render_);
    ui::SetSystemInterface(&system_);
    ASSERT_TRUE(ui::Initialise());
    context_ = ui::CreateContext(kContext, {390, 844});
    ASSERT_NE(context_, nullptr);

    OnboardingPorts ports;
    ports.load_identity = []() {
      ProfileIdentityView view;
      view.ready = true;
      view.nickname = "user"; // a fresh identity's placeholder
      view.registered = "no";
      return view;
    };
    ports.register_identity = [this](const std::string& nickname) -> Roe<void> {
      registered_.push_back(nickname);
      if (register_fails_) {
        return AppError::Network(Err::Network::Unreachable, "no network");
      }
      return {};
    };
    ports.is_completed = []() { return false; };
    ports.set_completed = [this](bool completed) { completed_calls_.push_back(completed); };
    ports.mount = [this](const std::string& body) { mounts_.push_back(body); };
    ports.on_registered = [this]() { ++registered_calls_; };
    ports.on_back = [this]() { ++back_calls_; };
    controller_.BindPorts(ports);
    ASSERT_TRUE(controller_.RegisterModel(context_));
    ASSERT_TRUE(controller_.Start());
    ASSERT_TRUE(controller_.IsActive());
    document_ = context_->LoadDocumentFromMemory("<rml><head></head><body>" + View("onboarding.rml") + "</body></rml>");
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
  }
  void TearDown() override {
    controller_.BindPorts({});
    DataModelHost::Instance().Clear();
    ui::RemoveContext(kContext);
    ui::Shutdown();
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
    AppRuntime::Shutdown();
    OnboardingController::ClearInstance();
  }

  ui::Element* Field() { return document_->QuerySelector("input.field"); }
  ui::Element* Register() { return document_->QuerySelector(".btn-primary"); }
  bool RegisterOff() {
    context_->Update();
    return Register()->HasAttribute("disabled");
  }
  /** One keystroke: the field's change event carries the whole new text, as the text input sends it. */
  void TypeSoFar(const std::string& text) {
    ui::Dictionary parameters;
    parameters["value"] = ui::String(text.c_str());
    Field()->DispatchEvent(ui::EventId::Change, parameters);
    context_->Update();
  }
  void TapRegister() {
    context_->Update();
    Register()->DispatchEvent(ui::EventId::Click, {});
    context_->Update();
  }

  NullRender render_;
  QuietSystem system_;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  OnboardingController controller_;
  std::vector<std::string> registered_;
  bool register_fails_ = false;
  std::vector<bool> completed_calls_;
  std::vector<std::string> mounts_;
  int registered_calls_ = 0;
  int back_calls_ = 0;
  ui::Element* Back() { return document_->QuerySelector(".btn-neutral"); }
};

TEST_F(OnboardingNameFieldRenderTest, RegisterIsOffWhileTheFieldStartsEmpty) {
  EXPECT_TRUE(RegisterOff());
  TapRegister();
  EXPECT_TRUE(registered_.empty());
}

TEST_F(OnboardingNameFieldRenderTest, TheFirstTypedCharacterTurnsRegisterOnWithoutEnter) {
  TypeSoFar("a");
  EXPECT_FALSE(RegisterOff());
  TapRegister();
  ASSERT_EQ(registered_.size(), 1u);
  EXPECT_EQ(registered_[0], "a");
}

TEST_F(OnboardingNameFieldRenderTest, TypingAndErasingKeepsRegisterInStepWithTheField) {
  TypeSoFar("Ann");
  EXPECT_FALSE(RegisterOff());
  TypeSoFar("An");
  EXPECT_FALSE(RegisterOff());
  TypeSoFar(" ");
  EXPECT_TRUE(RegisterOff()) << "spaces alone are no name";
  TypeSoFar("");
  EXPECT_TRUE(RegisterOff());
}

TEST_F(OnboardingNameFieldRenderTest, ATapNeverClearsTheField) {
  TypeSoFar("Bo");
  TapRegister();
  ASSERT_EQ(registered_.size(), 1u);
  EXPECT_EQ(registered_[0], "Bo");
  EXPECT_FALSE(RegisterOff()) << "the tap left the typed name in place";
}

// Registering works: the wizard is done at once (no account page, no find-friends page) and its overlay is cleared.
TEST_F(OnboardingNameFieldRenderTest, ARegisteredNameFinishesTheWizardAndOpensTheApp) {
  TypeSoFar("Ann");
  TapRegister();
  ASSERT_EQ(registered_.size(), 1u);
  EXPECT_EQ(completed_calls_, std::vector<bool>{true});
  EXPECT_EQ(registered_calls_, 1) << "the app goes on (Me → Profile, or what waited for the account)";
  EXPECT_FALSE(controller_.IsActive());
  ASSERT_FALSE(mounts_.empty());
  EXPECT_TRUE(mounts_.back().empty()) << "the overlay is cleared, nothing replaces the name page";
}

// Back closes the page with no account: nothing registered, nothing marked done, the app told (the card's waiting
// action goes). Not while a registration is under way.
TEST_F(OnboardingNameFieldRenderTest, BackLeavesThePageWithNoAccount) {
  TypeSoFar("Ann");
  ASSERT_NE(Back(), nullptr);
  Back()->DispatchEvent(ui::EventId::Click, {});
  context_->Update();
  EXPECT_FALSE(controller_.IsActive());
  EXPECT_TRUE(registered_.empty());
  EXPECT_TRUE(completed_calls_.empty());
  EXPECT_EQ(back_calls_, 1);
  EXPECT_EQ(registered_calls_, 0);
  ASSERT_FALSE(mounts_.empty());
  EXPECT_TRUE(mounts_.back().empty());
  EXPECT_TRUE(controller_.Start()) << "New account again opens it again";
}

// No network: the page stays, says so in plain words, nothing is marked done, and the button can be tapped again.
TEST_F(OnboardingNameFieldRenderTest, AFailedRegistrationStaysOnTheNamePageWithItsMessage) {
  register_fails_ = true;
  TypeSoFar("Ann");
  TapRegister();
  ASSERT_EQ(registered_.size(), 1u);
  EXPECT_TRUE(completed_calls_.empty());
  EXPECT_TRUE(controller_.IsActive());
  ui::Element* error = document_->QuerySelector(".shell-pin-gate-error");
  ASSERT_NE(error, nullptr);
  EXPECT_NE(std::string(error->GetInnerRML().c_str()).find("reach the server"), std::string::npos)
      << error->GetInnerRML().c_str();
  EXPECT_FALSE(RegisterOff()) << "tap again";
  EXPECT_EQ(registered_calls_, 0);
  register_fails_ = false;
  TapRegister();
  EXPECT_EQ(registered_.size(), 2u);
  EXPECT_EQ(completed_calls_, std::vector<bool>{true});
  EXPECT_EQ(registered_calls_, 1);
}

// The page has the name block only: no account or find-friends block is left to show.
TEST_F(OnboardingNameFieldRenderTest, TheViewIsTheNamePageOnly) {
  const std::string rml = View("onboarding.rml");
  EXPECT_EQ(rml.find("step == 'account'"), std::string::npos);
  EXPECT_EQ(rml.find("step == 'friends'"), std::string::npos);
  EXPECT_EQ(rml.find("onboarding_next"), std::string::npos);
}

// An account that is already registered (a recovery phrase or link brought it over, or an older wizard stopped half
// way) shows no page: it is recorded as done at once, once, so what waits for it (LAN discovery) runs. "New account" is
// refused for it.
TEST(OnboardingControllerStartTest, ARegisteredAccountIsMarkedDoneWithoutAWizard) {
  OnboardingController controller;
  std::vector<bool> completed_calls;
  std::vector<std::string> mounts;
  OnboardingPorts ports;
  ports.load_identity = []() {
    ProfileIdentityView view;
    view.ready = true;
    view.registered = "yes";
    view.nickname = "alice";
    return view;
  };
  ports.is_completed = []() { return false; };
  ports.set_completed = [&](bool completed) { completed_calls.push_back(completed); };
  ports.mount = [&](const std::string& body) { mounts.push_back(body); };
  controller.BindPorts(std::move(ports));
  controller.MarkDoneIfRegistered();
  EXPECT_FALSE(controller.IsActive());
  EXPECT_EQ(completed_calls, std::vector<bool>{true});
  EXPECT_FALSE(controller.Start()) << "a registered identity never gets the new-account page";
  EXPECT_FALSE(controller.IsActive());
  EXPECT_TRUE(mounts.empty()) << "no wizard is mounted";
}

// An identity that is not registered gets the page from "New account" even when an older build marked setup done
// (its old wizard had a Skip): the flag does not decide.
TEST(OnboardingControllerStartTest, AnUnregisteredIdentityGetsThePageWhateverTheFlagSays) {
  OnboardingController controller;
  int mounts = 0;
  OnboardingPorts ports;
  ports.load_identity = []() {
    ProfileIdentityView view;
    view.ready = true;
    view.registered = "no";
    return view;
  };
  ports.is_completed = []() { return true; };
  ports.set_completed = [](bool) {};
  ports.mount = [&](const std::string&) { ++mounts; };
  controller.BindPorts(std::move(ports));
  controller.MarkDoneIfRegistered();
  EXPECT_FALSE(controller.IsActive()) << "nothing opens by itself";
  EXPECT_EQ(mounts, 0);
  EXPECT_TRUE(controller.Start());
  EXPECT_TRUE(controller.IsActive());
}

TEST(OnboardingControllerStartTest, NothingIsRecordedBeforeTheIdentityIsReadyOrOnceDone) {
  for (const bool ready : {false, true}) {
    OnboardingController controller;
    int completed_calls = 0;
    OnboardingPorts ports;
    ports.load_identity = [ready]() {
      ProfileIdentityView view;
      view.ready = ready;
      view.registered = "yes"; // registered both times: only "not ready" or "already done" holds the write back
      return view;
    };
    ports.is_completed = [ready]() { return ready; }; // ready: already done
    ports.set_completed = [&](bool) { ++completed_calls; };
    ports.mount = [](const std::string&) {};
    controller.BindPorts(std::move(ports));
    controller.MarkDoneIfRegistered();
    EXPECT_FALSE(controller.IsActive());
    EXPECT_EQ(completed_calls, 0) << "ready=" << ready;
  }
}

} // namespace
} // namespace pbr
