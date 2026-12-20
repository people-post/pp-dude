// The ask-AI panel's chats (AskAiThreads) with no messaging up: nothing is read or made, PP Support says why it cannot
// be reached, and the privacy card's "seen" is remembered in the profile.
#include "config/SessionStore.h"
#include "present/chat/AskAiThreads.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace pp::dude::present {
namespace {

class FakeThreadsHost : public AskAiThreadsHost {
public:
  explicit FakeThreadsHost(SessionStore& store) : store_(store) {}
  ConversationsFacade* Facade() const override { return nullptr; }
  bool MessagingIsReady() const override { return false; }
  const SessionStore* ProfileStore() const override { return &store_; }
  SessionStore* ProfileStore() override { return &store_; }
  void SyncShellSessions() override { ++syncs; }
  SendMark AskAiSendMarkOf(const ThreadMessage&, int64_t, std::optional<int64_t>&) const override { return {}; }

  int syncs = 0;

private:
  SessionStore& store_;
};

class AskAiThreadsTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp-ask-ai-threads-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "-" +
            ::testing::UnitTest::GetInstance()->current_test_info()->name());
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    BootstrapResult boot;
    boot.profile_data_dir = dir_.string();
    store_.Initialize(boot);
  }
  void TearDown() override { std::filesystem::remove_all(dir_); }

  std::filesystem::path dir_;
  SessionStore store_;
  FakeThreadsHost host_{store_};
  AskAiThreads threads_{host_};
};

TEST_F(AskAiThreadsTest, WithNoMessagingNothingIsReadOrMade) {
  EXPECT_EQ(threads_.SharedThread(/*create=*/true), "");
  EXPECT_EQ(threads_.NewThread(), "");
  EXPECT_EQ(threads_.StoreQuestion("ai-1", "why?"), "");
  EXPECT_FALSE(threads_.LastIsQuestion("ai-1"));
  EXPECT_TRUE(threads_.SupportMessages("support-1", 10).empty());
  threads_.SyncInbox();
  EXPECT_EQ(host_.syncs, 0) << "the chats list is not drawn for nothing";
}

TEST_F(AskAiThreadsTest, SupportIsUnavailableUntilItsPortIsBound) {
  const auto none = threads_.EnsureSupport();
  ASSERT_FALSE(none);
  EXPECT_FALSE(none.error().user.empty()) << "the panel says why";
  threads_.BindEnsureSupport([]() -> Roe<std::string> { return std::string("support-1"); });
  const auto bound = threads_.EnsureSupport();
  ASSERT_TRUE(bound);
  EXPECT_EQ(*bound, "support-1");
}

TEST_F(AskAiThreadsTest, NothingIsSentToSupportWithoutAnAccountOrMessaging) {
  const auto sent = threads_.SendToSupport("support-1", "hello");
  ASSERT_FALSE(sent);
  EXPECT_FALSE(sent.error().user.empty());
  EXPECT_EQ(host_.syncs, 0);
}

TEST_F(AskAiThreadsTest, ThePrivacyCardIsRememberedAsSeen) {
  EXPECT_FALSE(threads_.IntroSeen());
  threads_.MarkIntroSeen();
  EXPECT_TRUE(threads_.IntroSeen());
  EXPECT_TRUE(store_.Snapshot().profile_prefs.ai_panel_intro_seen);
}

} // namespace
} // namespace pp::dude::present
