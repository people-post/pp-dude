// No account yet (DEV/DESIGN-register-later.md § 2–§ 5): the account state is read from the identity view only
// (unknown / registered / unregistered); RequireAccount is the one check; every entry that needs an account opens the
// same "New account / I already have an account" card; "New account" leads to the name page and, once registered, to
// Me → Profile and then what waited; "I already have an account" confirms, sets the in-memory request and resets.
#include "gui/AccountGate.h"

#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "core/error/AppError.h"
#include "feature/settings/SettingsCommands.h"
#include "foundation/data/Config.h"
#include "foundation/data/SessionStore.h"
#include "foundation/data/UserPreferences.h"
#include "foundation/i18n/LocalizationService.h"
#include "gui/PinPromptPorts.h"
#include "gui/SettingsController.h"
#include "gui/UserFeedback.h"
#include "gui/contacts/ContactsController.h"
#include "gui/contacts/PeoplePickerController.h"
#include "gui/onboarding/OnboardingController.h"
#include "gui/shell/DataModelHost.h"
#include "lib/ui/UiEditSession.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace pbr {
namespace {

ProfileIdentityView View(const bool ready, const bool registered) {
  ProfileIdentityView view;
  view.ready = ready;
  view.registered = registered ? "yes" : "no";
  return view;
}

/** An AccountGate over fake ports: what it asked for is recorded. */
class AccountGateTest : public ::testing::Test {
protected:
  void SetUp() override {
    AccountGatePorts ports;
    ports.load_identity = [this]() { return identity_; };
    ports.vault_open = [this]() { return vault_open_; };
    ports.unlock_in_progress = [this]() { return unlock_in_progress_; };
    ports.mount_sheet = [this](const std::string& body) { sheets_.push_back(body); };
    ports.start_new_account = [this]() {
      ++name_pages_;
      return name_page_opens_;
    };
    ports.profile_pristine = [this]() { return pristine_; };
    ports.confirm_wipe = [this](std::function<void()> on_continue) {
      ++confirms_;
      confirm_continue_ = std::move(on_continue);
    };
    ports.reset_profile = [this]() -> Roe<void> {
      ++resets_;
      restore_requested_during_reset_ = gate_.RestoreRequested();
      if (reset_fails_) {
        return AppError::Storage(Err::Storage::Failed, "Failed to delete profile data: busy");
      }
      return {};
    };
    ports.reset_failed = [this](const Error&) { ++reset_failures_; };
    ports.retry_storage = [this]() { ++retries_; };
    ports.run_after_frame = [this](std::function<void()> fn) {
      if (defer_) {
        deferred_ = std::move(fn);
      } else {
        fn();
      }
    };
    ports.after_registered = [this]() { order_.push_back("network"); };
    ports.open_profile = [this]() { order_.push_back("profile"); };
    ports.on_state_changed = [this](const AccountState state) { states_.push_back(state); };
    gate_.BindPorts(std::move(ports));
  }

  bool SheetUp() const { return !sheets_.empty() && !sheets_.back().empty(); }

  AccountGate gate_;
  ProfileIdentityView identity_; // not ready
  bool vault_open_ = false;
  bool unlock_in_progress_ = false;
  bool pristine_ = false;
  bool reset_fails_ = false;
  bool defer_ = false;
  std::function<void()> deferred_;
  bool restore_requested_during_reset_ = false;
  std::vector<std::string> sheets_;
  int name_pages_ = 0;
  bool name_page_opens_ = true;
  int confirms_ = 0;
  std::function<void()> confirm_continue_;
  int resets_ = 0;
  int reset_failures_ = 0;
  int retries_ = 0;
  std::vector<std::string> order_;
  std::vector<AccountState> states_;
};

TEST(AccountStateTest, TheStateIsTheIdentityViewsOnly) {
  EXPECT_EQ(AccountStateOf(View(false, false)), AccountState::Unknown);
  EXPECT_EQ(AccountStateOf(View(false, true)), AccountState::Unknown) << "not read yet: nothing decided";
  EXPECT_EQ(AccountStateOf(View(true, false)), AccountState::Unregistered);
  EXPECT_EQ(AccountStateOf(View(true, true)), AccountState::Registered);
  EXPECT_STREQ(AccountPageViewKey(AccountState::Registered, false), "");
  EXPECT_STREQ(AccountPageViewKey(AccountState::Unregistered, false), "card");
  EXPECT_STREQ(AccountPageViewKey(AccountState::Unknown, false), "loading");
  EXPECT_STREQ(AccountPageViewKey(AccountState::Unknown, true), "failed");
}

// Unknown (the vault not open, the identity not read): the pages wait, nothing is offered, nothing runs yet.
TEST_F(AccountGateTest, UnknownShowsLoadingAndOffersNothing) {
  gate_.Refresh();
  EXPECT_EQ(gate_.State(), AccountState::Unknown);
  EXPECT_EQ(gate_.PageView(), "loading");
  int ran = 0;
  gate_.RequireAccount([&] { ++ran; });
  EXPECT_EQ(ran, 0);
  EXPECT_TRUE(sheets_.empty()) << "no card while nothing is known";
  EXPECT_FALSE(gate_.OnNewAccount()) << "refused";
  EXPECT_FALSE(gate_.OnHaveAccount()) << "refused";
  EXPECT_EQ(name_pages_, 0);
  EXPECT_EQ(resets_, 0);
}

// A registered user at a cold start (and offline: the identity is local): never the card. What was asked for while the
// state was unknown (a link at the cold start) runs once it is known.
TEST_F(AccountGateTest, ARegisteredUserAtAColdStartNeverSeesTheCard) {
  int ran = 0;
  gate_.RequireAccount([&] { ++ran; }); // a link before the unlock
  identity_ = View(true, true);         // offline makes no difference: the view is the device's
  gate_.Refresh();
  EXPECT_EQ(gate_.State(), AccountState::Registered);
  EXPECT_EQ(gate_.PageView(), "");
  EXPECT_EQ(ran, 1);
  gate_.RequireAccount([&] { ++ran; });
  EXPECT_EQ(ran, 2) << "at once";
  EXPECT_TRUE(sheets_.empty());
  EXPECT_FALSE(gate_.OfferCardIfNoAccount()) << "Set up account renews as before";
  EXPECT_FALSE(gate_.OnNewAccount()) << "a registered identity never gets the new-account page";
  EXPECT_FALSE(gate_.OnHaveAccount()) << "nor the wipe of I already have an account";
  EXPECT_EQ(name_pages_, 0);
  EXPECT_EQ(confirms_, 0);
  EXPECT_EQ(resets_, 0);
}

// Not registered: the action waits behind the card; a newer one replaces it; closing the card drops it.
TEST_F(AccountGateTest, AnUnregisteredEntryOpensTheCardAndItsActionWaits) {
  identity_ = View(true, false);
  gate_.Refresh();
  EXPECT_EQ(gate_.PageView(), "card");
  std::vector<std::string> ran;
  gate_.RequireAccount([&] { ran.push_back("first"); });
  EXPECT_TRUE(SheetUp());
  EXPECT_NE(sheets_.back().find("account_new()"), std::string::npos) << "the sheet's own view";
  gate_.RequireAccount([&] { ran.push_back("second"); });
  EXPECT_TRUE(gate_.HasPendingAction());
  EXPECT_TRUE(ran.empty());
  gate_.CloseCard();
  EXPECT_FALSE(SheetUp());
  EXPECT_FALSE(gate_.HasPendingAction());

  // Closed, then an account made from Me → Profile: the old action does not come back.
  ASSERT_TRUE(gate_.OfferCardIfNoAccount());
  ASSERT_TRUE(gate_.OnNewAccount());
  identity_ = View(true, true);
  gate_.OnRegistered();
  EXPECT_TRUE(ran.empty());
  EXPECT_EQ(order_, (std::vector<std::string>{"network", "profile"}));
}

// An invite link with no account: the card; New account; the name page; registered → the network starts, Me → Profile
// opens, then the waiting action (the add-contact confirmation) runs over it.
TEST_F(AccountGateTest, ANewAccountRunsTheWaitingActionAfterOpeningTheProfile) {
  identity_ = View(true, false);
  gate_.Refresh();
  gate_.RequireAccount([&] { order_.push_back("add this friend?"); });
  ASSERT_TRUE(gate_.OnNewAccount());
  EXPECT_EQ(name_pages_, 1);
  EXPECT_FALSE(SheetUp()) << "the sheet gives way to the name page";
  EXPECT_TRUE(gate_.HasPendingAction()) << "kept for after the registration";
  identity_ = View(true, true);
  gate_.OnRegistered();
  EXPECT_EQ(order_, (std::vector<std::string>{"network", "profile", "add this friend?"}));
  EXPECT_EQ(gate_.State(), AccountState::Registered);
  EXPECT_EQ(states_.back(), AccountState::Registered) << "the recovery card follows";
}

TEST_F(AccountGateTest, ANewAccountWithNothingWaitingGoesToTheProfile) {
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnNewAccount());
  identity_ = View(true, true);
  gate_.OnRegistered();
  EXPECT_EQ(order_, (std::vector<std::string>{"network", "profile"}));
}

// While the vault is still being made (unknown) a link comes: it waits, and the card opens once the state is known.
TEST_F(AccountGateTest, AnActionAskedWhileTheVaultIsMadeOpensTheCardOnceKnown) {
  unlock_in_progress_ = true;
  vault_open_ = true;
  gate_.Refresh();
  EXPECT_EQ(gate_.PageView(), "loading") << "still starting: not a failure";
  int ran = 0;
  gate_.RequireAccount([&] { ++ran; });
  EXPECT_TRUE(sheets_.empty());
  unlock_in_progress_ = false;
  identity_ = View(true, false);
  gate_.Refresh();
  EXPECT_TRUE(SheetUp());
  EXPECT_EQ(ran, 0);
}

// The vault could not be made, or it opened but the identity cannot be read: "storage not ready" with Retry, never an
// endless spinner and never the card.
TEST_F(AccountGateTest, StorageThatIsNotReadyOffersRetryInsteadOfTheCard) {
  gate_.SetStorageFailed(true); // the silent first-run completion failed
  EXPECT_EQ(gate_.PageView(), "failed");
  gate_.OnRetry();
  EXPECT_EQ(retries_, 1);
  EXPECT_EQ(gate_.PageView(), "loading");

  vault_open_ = true; // open, nothing starting, yet no identity
  gate_.Refresh();
  EXPECT_EQ(gate_.PageView(), "failed");
  int ran = 0;
  gate_.RequireAccount([&] { ++ran; });
  EXPECT_TRUE(sheets_.empty());
  identity_ = View(true, false);
  gate_.Refresh();
  EXPECT_EQ(gate_.PageView(), "card") << "known again: the failure line goes";
  EXPECT_FALSE(gate_.StorageFailed());
}

// "I already have an account" with something to lose: asked first; Cancel does nothing at all.
TEST_F(AccountGateTest, HaveAccountWithDataAsksFirstAndCancelDoesNothing) {
  identity_ = View(true, false);
  gate_.Refresh();
  gate_.RequireAccount([] {});
  ASSERT_TRUE(gate_.OnHaveAccount());
  EXPECT_EQ(confirms_, 1);
  EXPECT_FALSE(gate_.HasPendingAction()) << "this device is reset: nothing of it waits";
  EXPECT_EQ(resets_, 0);
  EXPECT_FALSE(gate_.RestoreRequested());
  // Cancel: on_continue is simply never called.
  confirm_continue_ = nullptr;
  EXPECT_EQ(resets_, 0);
}

// Continue: the request flag is set before the reset (the gate's fork reads it inside the reset), the reset runs once.
TEST_F(AccountGateTest, HaveAccountContinueSetsTheRequestThenResetsOnce) {
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnHaveAccount());
  ASSERT_TRUE(confirm_continue_);
  confirm_continue_();
  EXPECT_EQ(resets_, 1);
  EXPECT_TRUE(restore_requested_during_reset_) << "the restore-only fork comes up inside the reset";
  EXPECT_TRUE(gate_.RestoreRequested()) << "kept until the restore succeeds or the person goes back";
  gate_.ClearRestoreRequest(); // a restore / link succeeded, or Back on the fork
  EXPECT_FALSE(gate_.RestoreRequested());
}

// A pristine profile (nothing made since it was set up silently): no question.
TEST_F(AccountGateTest, HaveAccountOnAPristineProfileGoesStraightOn) {
  pristine_ = true;
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnHaveAccount());
  EXPECT_EQ(confirms_, 0);
  EXPECT_EQ(resets_, 1);
}

// The reset blocks for a few seconds: the busy state is set (and the sheet up) at once, the reset has not run yet, a
// second tap is ignored; once the deferred task ran, the reset ran exactly once and the busy state is gone.
TEST_F(AccountGateTest, HaveAccountShowsBusyAtOnceAndRunsTheResetAfterTheFrame) {
  pristine_ = true;
  defer_ = true;
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnHaveAccount());
  EXPECT_TRUE(gate_.Busy());
  EXPECT_EQ(resets_, 0) << "the reset waits for the next frame";
  EXPECT_TRUE(SheetUp()) << "the busy card is on screen";
  EXPECT_FALSE(gate_.OnHaveAccount()) << "a second tap while busy does nothing";
  EXPECT_FALSE(gate_.OnNewAccount());
  gate_.CloseCard();
  EXPECT_TRUE(SheetUp()) << "the card cannot be closed under the reset";
  ASSERT_TRUE(deferred_);
  deferred_();
  EXPECT_EQ(resets_, 1);
  EXPECT_FALSE(gate_.Busy());
  EXPECT_FALSE(SheetUp());
  EXPECT_TRUE(gate_.RestoreRequested());
}

// With something to lose: the busy state starts at Continue, not at the first tap (the question comes first).
TEST_F(AccountGateTest, HaveAccountWithDataShowsBusyAtContinue) {
  defer_ = true;
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnHaveAccount());
  EXPECT_FALSE(gate_.Busy());
  ASSERT_TRUE(confirm_continue_);
  confirm_continue_();
  EXPECT_TRUE(gate_.Busy());
  EXPECT_EQ(resets_, 0);
  deferred_();
  EXPECT_EQ(resets_, 1);
  EXPECT_FALSE(gate_.Busy());
}

// The reset failed: the busy state ends with it, the failure is said, the card can be used again.
TEST_F(AccountGateTest, AFailedResetEndsTheBusyState) {
  pristine_ = true;
  defer_ = true;
  reset_fails_ = true;
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnHaveAccount());
  deferred_();
  EXPECT_FALSE(gate_.Busy());
  EXPECT_EQ(reset_failures_, 1);
  defer_ = false;
  EXPECT_TRUE(gate_.OnHaveAccount()) << "tapping again works";
}

// The reset failed: the flag goes with it, the failure is said, the app stays; a later reset (Settings) by a registered
// user then shows no restore-only fork.
TEST_F(AccountGateTest, AFailedResetClearsTheRequest) {
  pristine_ = true;
  reset_fails_ = true;
  identity_ = View(true, false);
  gate_.Refresh();
  ASSERT_TRUE(gate_.OnHaveAccount());
  EXPECT_EQ(resets_, 1);
  EXPECT_EQ(reset_failures_, 1);
  EXPECT_FALSE(gate_.RestoreRequested());
}

// The name page refusing to open must not leave the card closed with the action still waiting: it would fire at a
// later, unrelated registration.
TEST_F(AccountGateTest, ANamePageThatDoesNotOpenDropsTheWaitingAction) {
  identity_ = View(true, false);
  gate_.Refresh();
  std::vector<std::string> ran;
  gate_.RequireAccount([&] { ran.push_back("stale"); });
  name_page_opens_ = false;
  EXPECT_FALSE(gate_.OnNewAccount());
  EXPECT_EQ(name_pages_, 1);
  EXPECT_FALSE(SheetUp());
  EXPECT_FALSE(gate_.HasPendingAction());

  // A registration made some other way afterwards (Me → Profile): the old action does not come back.
  identity_ = View(true, true);
  gate_.OnRegistered();
  EXPECT_TRUE(ran.empty());
  EXPECT_EQ(order_, (std::vector<std::string>{"network", "profile"}));
}

// A newer waiting action replaces the old one, and the old one is destroyed with what it holds, not kept alive.
TEST_F(AccountGateTest, AReplacedWaitingActionIsDestroyed) {
  identity_ = View(true, false);
  gate_.Refresh();
  const auto first = std::make_shared<int>(1);
  const auto second = std::make_shared<int>(2);
  gate_.RequireAccount([first] { (void)first; });
  EXPECT_EQ(first.use_count(), 2);
  gate_.RequireAccount([second] { (void)second; });
  EXPECT_EQ(first.use_count(), 1) << "the replaced action was destroyed";
  EXPECT_EQ(second.use_count(), 2);
  gate_.CloseCard();
  EXPECT_EQ(second.use_count(), 1) << "closing the card destroys the one that waited";
}

// The system Back / Escape closes the card like its own close button, and drops what waited.
TEST_F(AccountGateTest, BackAndEscapeCloseTheCardAndDropTheWaitingAction) {
  identity_ = View(true, false);
  gate_.Refresh();
  EXPECT_FALSE(gate_.DismissCardIfShown()) << "no card: Back is not ours";
  std::vector<std::string> ran;
  gate_.RequireAccount([&] { ran.push_back("waiting"); });
  ASSERT_TRUE(SheetUp());
  EXPECT_TRUE(gate_.DismissCardIfShown());
  EXPECT_FALSE(SheetUp());
  EXPECT_FALSE(gate_.HasPendingAction());
  EXPECT_FALSE(gate_.DismissCardIfShown()) << "a second Back goes on to the page under it";
  identity_ = View(true, true);
  gate_.OnRegistered();
  EXPECT_TRUE(ran.empty());
}

// Me → Profile's "Set up account" with no account: the card, nothing waiting (registering is not replayed).
TEST_F(AccountGateTest, SetUpAccountOpensTheCardWithNothingWaiting) {
  identity_ = View(true, false);
  gate_.Refresh();
  EXPECT_TRUE(gate_.OfferCardIfNoAccount());
  EXPECT_TRUE(SheetUp());
  EXPECT_FALSE(gate_.HasPendingAction());
}

TEST(AccountAllowsTest, WithNoGateInstalledEverythingRunsAsBefore) {
  ASSERT_EQ(AccountGate::Installed(), nullptr);
  EXPECT_TRUE(AccountAllows([] {}));
  EXPECT_FALSE(AccountKnownMissing());
  int ran = 0;
  RequireAccount([&] { ++ran; });
  EXPECT_EQ(ran, 1);
}

// --- Each entry that needs an account, through its real controller ------------------------------------------------

/** Installs a gate whose identity is ready and not registered; records the sheets it mounts. */
class InstalledGate {
public:
  InstalledGate() {
    AccountGatePorts ports;
    ports.load_identity = [this]() { return View(true, registered); };
    ports.mount_sheet = [this](const std::string& body) { sheet_up = !body.empty(); };
    gate.BindPorts(std::move(ports));
    gate.Refresh();
    AccountGate::Install(&gate);
  }
  ~InstalledGate() { AccountGate::Install(nullptr); }
  /** The card came up with something waiting; closed again for the next entry. */
  bool TookCardAndReset() {
    const bool took = sheet_up && gate.HasPendingAction();
    gate.CloseCard();
    return took;
  }
  AccountGate gate;
  bool registered = false;
  bool sheet_up = false;
};

// The scan entries ask for the account before the camera (and its permission prompt) opens; once registered, the same
// tap goes on to the camera.
TEST(AccountEntryTest, ScanAsksForTheAccountBeforeTheCameraOpens) {
  InstalledGate installed;
  ContactsController contacts;
  int cameras = 0;
  contacts.BindScanPorts({.scan_qr = [&](QrScanResultCallback) { ++cameras; }});
  contacts.OnScanQr();
  EXPECT_EQ(cameras, 0) << "no camera for an identity that is not registered";
  EXPECT_TRUE(installed.sheet_up);
  EXPECT_TRUE(installed.gate.HasPendingAction());
  installed.registered = true;
  installed.gate.Refresh();
  EXPECT_EQ(cameras, 1) << "once registered, the tap goes on";
  contacts.BindScanPorts({});
}

TEST(AccountEntryTest, EveryContactsEntryOpensTheCard) {
  InstalledGate installed;
  ContactsController contacts;
  contacts.OpenNewChatPage();
  EXPECT_TRUE(installed.TookCardAndReset()) << "new chat";
  contacts.OnAddContact();
  EXPECT_TRUE(installed.TookCardAndReset()) << "add contact / desktop add by ID / find someone";
  contacts.OpenAddContactPage();
  EXPECT_TRUE(installed.TookCardAndReset()) << "the add-contact page";
  contacts.OnFindSomeone();
  EXPECT_TRUE(installed.TookCardAndReset()) << "find someone";
  contacts.OpenMyQr();
  EXPECT_TRUE(installed.TookCardAndReset()) << "my QR code";
  contacts.OfferInvite("pp-browser-contact-v1:AAAA");
  EXPECT_TRUE(installed.TookCardAndReset()) << "an invite link";
  PeoplePickerController picker;
  picker.OpenFree();
  EXPECT_TRUE(installed.TookCardAndReset()) << "new group / message a contact";
}

// --- Me's entries, through the real SettingsController's events ---------------------------------------------------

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

constexpr const char* kSettingsContext = "account-entries-settings-test";

TEST(AccountEntryTest, EveryMeEntryThatNeedsTheAccountOpensTheCardAndNothingElseRuns) {
  AppRuntime::Initialize();
  while (UiEditSession::Instance().RemountBlocking()) {
    UiEditSession::Instance().EndRemount();
  }
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  NullRender render;
  QuietSystem system;
  ui::SetRenderInterface(&render);
  ui::SetSystemInterface(&system);
  ASSERT_TRUE(ui::Initialise());
  ui::Context* context = ui::CreateContext(kSettingsContext, {400, 800});
  ASSERT_NE(context, nullptr);
  const auto root = std::filesystem::temp_directory_path() / ("pp_account_entries_" + util::GenerateUuid());
  std::filesystem::create_directories(root / "profile");
  // Removed on every way out of the test, a failed ASSERT included.
  struct RemoveRoot {
    std::filesystem::path path;
    ~RemoveRoot() {
      std::error_code remove_ec;
      std::filesystem::remove_all(path, remove_ec);
    }
  } remove_root{root};
  {
    SessionStore store;
    BootstrapResult bootstrap{};
    bootstrap.config = Config::DefaultAppConfig();
    bootstrap.config_path = (root / "config.json").string();
    bootstrap.data_dir = root.string();
    bootstrap.profile_data_dir = (root / "profile").string();
    bootstrap.profile_prefs = UserPreferences::DefaultProfile();
    store.SetUiDemo(false);
    store.Initialize(std::move(bootstrap));
    SettingsController settings;
    SettingsCommands commands;
    int cameras = 0;
    int phrases = 0;
    commands.session_store = [&store]() -> SessionStore& { return store; };
    commands.scan_link_offer = [&](std::function<void(std::string)>) { ++cameras; };
    commands.recovery_phrase = [&](const SecretText&) -> Roe<std::optional<SecretText>> {
      ++phrases;
      return std::optional<SecretText>();
    };
    // The vault is open on the app's default PIN, and the identity is not registered.
    commands.load_pin_protection = []() {
      PinProtectionView view;
      view.ready = true;
      view.unlocked = true;
      return view;
    };
    commands.verify_pin = [](const SecretText&) -> Roe<void> { return {}; };
    commands.change_pin = [](const SecretText&, const SecretText&) -> Roe<void> { return {}; };
    commands.biometric_kind = []() { return std::string(); };
    int pin_changes_offered = 0;
    int pin_removals_offered = 0;
    PinPromptPorts prompts;
    prompts.show_change = [&](PinGateCheck, PinGateChange, std::optional<SecretText> current_pin) {
      ++pin_changes_offered;
      EXPECT_TRUE(current_pin.has_value()) << "on No PIN the current one is the app's, no step asks for it";
    };
    prompts.show_verify = [&](PinVerifyPurpose purpose, PinGateCheck, std::function<void()>) {
      if (purpose == PinVerifyPurpose::RemovePin) {
        ++pin_removals_offered;
      }
    };
    settings.BindPinPrompt(prompts);
    {
      ProfilePreferences prefs = store.Snapshot().profile_prefs;
      prefs.pin_is_default = true;
      ASSERT_TRUE(store.SaveProfilePrefs(prefs));
    }
    settings.BindCommands(commands);
    ASSERT_TRUE(settings.RegisterModel(context));
    InstalledGate installed;
    ui::ElementDocument* document = context->LoadDocumentFromMemory(
        "<rml><body><div data-model=\"settings\">"
        "<button id=\"copy_profile_id\" data-event-click=\"copy_profile_id()\">x</button>"
        "<button id=\"share_profile\" data-event-click=\"share_profile()\">x</button>"
        "<button id=\"change_pin\" data-event-click=\"change_pin()\">x</button>"
        "<button id=\"remove_pin\" data-event-click=\"remove_pin()\">x</button>"
        "<button id=\"toggle_biometric\" data-event-click=\"toggle_biometric()\">x</button>"
        "<button id=\"link_scan_offer\" data-event-click=\"link_scan_offer()\">x</button>"
        "<button id=\"link_paste_offer\" data-event-click=\"link_paste_offer()\">x</button>"
        "<button id=\"show_recovery_phrase\" data-event-click=\"show_recovery_phrase()\">x</button>"
        "<button id=\"save_account_copy\" data-event-click=\"save_account_copy()\">x</button>"
        "<button id=\"start_new_device_list\" data-event-click=\"start_new_device_list()\">x</button>"
        "<button id=\"register_profile\" data-event-click=\"register_profile()\">x</button>"
        "<button id=\"pick_profile_icon\" data-event-click=\"pick_profile_icon()\">x</button>"
        "<button id=\"edit_nickname\" data-event-click=\"edit_profile_nickname()\">x</button>"
        "<button id=\"select_profile\" data-event-click=\"select_section('profile')\">x</button>"
        "<button id=\"select_devices\" data-event-click=\"select_section('devices')\">x</button>"
        "<button id=\"select_appearance\" data-event-click=\"select_section('appearance')\">x</button>"
        "<p id=\"sel\">{{selected_id}}</p>"
        "</div></body></rml>");
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
    const auto click = [&](const char* id) {
      ui::Element* button = document->GetElementById(id);
      ASSERT_NE(button, nullptr) << id;
      button->DispatchEvent(ui::EventId::Click, {});
      context->Update();
    };
    for (const char* id : {"copy_profile_id", "share_profile", "link_scan_offer", "link_paste_offer",
                           "show_recovery_phrase", "save_account_copy", "start_new_device_list"}) {
      click(id);
      EXPECT_TRUE(installed.TookCardAndReset()) << id;
    }
    // Me → Security's own-lock rows belong to this device, not to an account: no card, they work as they do.
    click("change_pin");
    EXPECT_FALSE(installed.sheet_up) << "change PIN";
    EXPECT_EQ(pin_changes_offered, 1) << "the change-PIN pages opened";
    click("remove_pin");
    EXPECT_FALSE(installed.sheet_up) << "remove PIN";
    EXPECT_EQ(pin_removals_offered, 0) << "already No PIN: nothing to remove";
    click("toggle_biometric");
    EXPECT_FALSE(installed.sheet_up) << "face / fingerprint";
    EXPECT_FALSE(installed.gate.HasPendingAction());
    // "Set up account" and the photo: the card, nothing waiting (neither is replayed after a new account).
    for (const char* id : {"register_profile", "pick_profile_icon"}) {
      click(id);
      EXPECT_TRUE(installed.sheet_up) << id;
      EXPECT_FALSE(installed.gate.HasPendingAction()) << id;
      installed.gate.CloseCard();
    }
    const auto selected = [&]() { return std::string(document->GetElementById("sel")->GetInnerRML().c_str()); };
    // The own profile page (its name, photo, QR and ID) is an account's: the card, and the page is not shown.
    settings.RefreshLocalizedChrome(); // builds the section list
    settings.OnNavTabActivated();
    click("select_profile");
    EXPECT_TRUE(installed.sheet_up) << "the profile row opens the card";
    EXPECT_FALSE(installed.gate.HasPendingAction());
    EXPECT_EQ(selected(), "") << "the profile section is not shown";
    installed.gate.CloseCard();
    click("select_devices");
    EXPECT_TRUE(installed.sheet_up) << "the linked-devices page is an account's too";
    EXPECT_EQ(selected(), "");
    installed.gate.CloseCard();
    settings.OpenSection("profile"); // from elsewhere in the app (the Me tab is not showing: it opens a turn later)
    AppRuntime::RunUITasks();
    EXPECT_TRUE(installed.sheet_up);
    EXPECT_EQ(selected(), "");
    installed.gate.CloseCard();
    // A name or photo edit refuses in code, page or no page.
    bool nickname_saved = false;
    commands.save_profile_nickname = [&](const std::string&) -> Roe<void> {
      nickname_saved = true;
      return {};
    };
    settings.BindCommands(commands);
    click("edit_nickname");
    EXPECT_TRUE(installed.sheet_up) << "editing the name asks for the account first";
    installed.gate.CloseCard();
    settings.OnMeSurfaceClosed();
    EXPECT_FALSE(nickname_saved);
    // A purely local section stays reachable without an account.
    click("select_appearance");
    EXPECT_FALSE(installed.sheet_up);
    EXPECT_EQ(selected(), "appearance");
    // Registered (the flow that lands a new user on Me -> Profile): the page opens as before.
    installed.registered = true;
    installed.gate.Refresh();
    settings.OnNavTabActivated();
    click("select_profile");
    EXPECT_FALSE(installed.sheet_up);
    EXPECT_EQ(selected(), "profile");
    installed.registered = false;
    installed.gate.Refresh();
    EXPECT_EQ(cameras, 0) << "linking a device opened no camera";
    EXPECT_EQ(phrases, 0) << "no recovery phrase was read";
    AppRuntime::
        RunUITasks(); // the section pages' follow-up turns run now, not in a later test after `settings` is gone
    document->Close();
    settings.BindPinPrompt({});
    settings.BindCommands({});
  }
  DataModelHost::Instance().Clear();
  ui::RemoveContext(kSettingsContext);
  ui::Shutdown();
  ui::SetSystemInterface(nullptr);
  ui::SetRenderInterface(nullptr);
  AppRuntime::Shutdown();
  while (UiEditSession::Instance().RemountBlocking()) {
    UiEditSession::Instance().EndRemount(); // the page's remounts are over with the page
  }
}

// --- Registering: a retry after a lost answer ---------------------------------------------------------------------

/**
 * The relay's registry as pp-relay-apis keeps it (registerFinish): a key seen before is a renewal and answers 200. The
 * first answer here is lost on the way back (the client sees a network error) though the server registered the key.
 */
class FakeRegistry {
public:
  Roe<void> Register(const std::string& key) {
    const bool renewal = keys_.count(key) != 0;
    keys_.insert(key);
    ++requests_;
    if (lose_next_answer_) {
      lose_next_answer_ = false;
      return AppError::Network(Err::Network::Unreachable, "the answer was lost");
    }
    renewals_ += renewal ? 1 : 0;
    return {};
  }
  bool lose_next_answer_ = true;
  std::set<std::string> keys_;
  int requests_ = 0;
  int renewals_ = 0;
};

// The first registration reached the server but its answer was lost: the name page stays with its message, nothing
// is marked done; the second tap registers the same key again, the server answers it as a renewal, and the account is
// made — no special case on the client, the same call again.
TEST(AccountRegistrationTest, AFirstAttemptWhoseAnswerWasLostSucceedsOnTheSecondTap) {
  FakeRegistry registry;
  OnboardingController controller;
  OnboardingController::InstallInstance(controller);
  const std::string device_key = "the identity's key, made at install";
  int registered_calls = 0;
  std::vector<bool> completed;
  OnboardingPorts ports;
  ports.load_identity = []() {
    ProfileIdentityView view = View(true, false);
    view.nickname = "Ann"; // typed before (the nickname is saved locally before the request)
    return view;
  };
  ports.register_identity = [&](const std::string&) { return registry.Register(device_key); };
  ports.is_completed = []() { return false; };
  ports.set_completed = [&](const bool done) { completed.push_back(done); };
  ports.mount = [](const std::string&) {};
  ports.on_registered = [&]() { ++registered_calls; };
  controller.BindPorts(std::move(ports));
  ASSERT_TRUE(controller.Start());

  controller.OnRegister();
  EXPECT_TRUE(controller.IsActive()) << "still on the name page";
  EXPECT_TRUE(completed.empty());
  EXPECT_EQ(registered_calls, 0);
  EXPECT_EQ(registry.keys_.size(), 1u) << "the server has the key already";

  controller.OnRegister();
  EXPECT_FALSE(controller.IsActive());
  EXPECT_EQ(registry.requests_, 2);
  EXPECT_EQ(registry.keys_.size(), 1u) << "the same key both times";
  EXPECT_EQ(registry.renewals_, 1) << "answered as a renewal of the same key";
  EXPECT_EQ(completed, std::vector<bool>{true});
  EXPECT_EQ(registered_calls, 1);
  controller.BindPorts({});
  OnboardingController::ClearInstance();
}

} // namespace
} // namespace pbr
