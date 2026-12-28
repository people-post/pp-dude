// Messaging's upkeep as its own part (MessagingUpkeep), driven through a fake host with no messaging: the relay's
// "not registered" with "renew automatically" off shows the reconnect row and asks once; a tap reconnects; a poll
// that gets through takes the row down and says so; messaging going away takes the row down. With no facade there
// are no tasks: a registration the user asked for runs at once.
#include "config/SessionStore.h"
#include "present/chat/MessagingUpkeep.h"
#include "view/UserFeedback.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeUpkeepHost : public MessagingUpkeepHost {
public:
  explicit FakeUpkeepHost(SessionStore& store) : store_(store) {}
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return true; }
  bool MessagingReady() const override { return unlocked; }
  SessionStore& Store() override { return store_; }
  uint64_t MessagingSession() const override { return 1; }
  const std::shared_ptr<CoalescedRun>& UpkeepBriefKeyRun() const override { return brief_run_; }
  void UpkeepBriefKeyMintEnded(const BriefKeyMintEnd&) override { ++mint_ends; }
  void UpkeepIdentityChanged() override { ++identity_changes; }
  bool UpkeepRefreshContact(const std::string&, std::function<void(const ContactRefreshResult&)>) override {
    return false;
  }
  void UpkeepResend(const std::string& thread_id, const std::string&) override { resent.push_back(thread_id); }
  void UpkeepToast(const std::string& text) override { toasts.push_back(text); }

  bool unlocked = true;
  int mint_ends = 0;
  int identity_changes = 0;
  std::vector<std::string> resent, toasts;

private:
  SessionStore& store_;
  std::shared_ptr<CoalescedRun> brief_run_ = std::make_shared<CoalescedRun>();
};

class MessagingUpkeepTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp-messaging-upkeep-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "-" +
            ::testing::UnitTest::GetInstance()->current_test_info()->name());
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    BootstrapResult boot;
    boot.profile_data_dir = dir_.string();
    store_.Initialize(boot);
    ShellFeedbackPorts ports;
    ports.show_confirm = [this](const std::string& title, const std::string&, std::function<void(bool)> on_result,
                                const std::string&) {
      confirms_.push_back(title);
      on_confirm_ = std::move(on_result);
    };
    UserFeedback::BindPorts(std::move(ports));
    upkeep_.BindReconnectAccount([this](std::function<void(bool ok)> done) {
      ++reconnects_;
      if (done) {
        done(true);
      }
    });
  }
  void TearDown() override {
    UserFeedback::BindPorts({});
    std::filesystem::remove_all(dir_);
  }

  void SetAutoRenew(bool on) {
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    prefs.auto_renew_registration = on;
    ASSERT_TRUE(store_.SaveProfilePrefs(prefs));
  }

  std::filesystem::path dir_;
  SessionStore store_;
  FakeUpkeepHost host_{store_};
  ChatShellState shell_;
  MessagingUpkeep upkeep_{host_, shell_};
  std::vector<std::string> confirms_;
  std::function<void(bool)> on_confirm_;
  int reconnects_ = 0;
};

TEST_F(MessagingUpkeepTest, NotRegisteredWithAutoRenewOffShowsTheRowAndATapReconnects) {
  SetAutoRenew(false);
  upkeep_.OnFacadeBound(); // no facade: no tasks
  upkeep_.OnRelaySignal(RelayRegistrationSignal::NotRegistered);
  EXPECT_TRUE(shell_.show_reconnect_banner);
  ASSERT_EQ(confirms_.size(), 1u) << "asked once";
  ASSERT_TRUE(on_confirm_);
  on_confirm_(true);
  EXPECT_EQ(reconnects_, 1);

  upkeep_.OnRelaySignal(RelayRegistrationSignal::PollOk);
  EXPECT_FALSE(shell_.show_reconnect_banner);
  EXPECT_EQ(host_.toasts.size(), 1u) << "after a tap, \"Reconnected\" is said";

  upkeep_.OnReconnectTapped(); // connected again: nothing to reconnect
  EXPECT_EQ(reconnects_, 1);
}

TEST_F(MessagingUpkeepTest, WhileLockedNothingShowsAndMessagingGoingAwayTakesTheRowDown) {
  SetAutoRenew(false);
  host_.unlocked = false;
  upkeep_.OnRelaySignal(RelayRegistrationSignal::NotRegistered);
  EXPECT_FALSE(shell_.show_reconnect_banner);
  EXPECT_TRUE(confirms_.empty());

  host_.unlocked = true;
  upkeep_.OnRelaySignal(RelayRegistrationSignal::NotRegistered);
  ASSERT_TRUE(shell_.show_reconnect_banner);
  upkeep_.OnMessagingGone();
  EXPECT_FALSE(shell_.show_reconnect_banner);
}

TEST_F(MessagingUpkeepTest, WithNoTasksARegistrationRunsAtOnceAndTheTaskCallsDoNothing) {
  bool ran = false;
  upkeep_.RunWhenRegistrationIdle([&ran](std::function<void()> release) {
    ran = true;
    release();
  });
  EXPECT_TRUE(ran);
  upkeep_.RenewRegistration();
  upkeep_.MintBriefKey("https://llm.example/v1");
  upkeep_.RetryBriefKeyMint();
  upkeep_.OnMessagingTornDown();
  EXPECT_EQ(host_.mint_ends, 0);
  EXPECT_EQ(host_.identity_changes, 0);
}

} // namespace
} // namespace pp::dude::present
