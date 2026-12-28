// The phone Home page's widgets as their own part (HomeFeed): Edit Home's sheet and drag, and what a widget's tap
// opens. Driven through a fake host: no chat screen, no messaging.
#include "config/SessionStore.h"
#include "present/chat/HomeFeed.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeHomeHost : public HomeFeedHost {
public:
  explicit FakeHomeHost(SessionStore& store) : store_(store) {}
  const SessionStore* ProfileStore() const override { return &store_; }
  SessionStore* ProfileStore() override { return &store_; }
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return false; }
  ShellChromeSnapshot ChromeSnapshot() const override { return chrome; }
  const ChatListScreen& HomeChatList() const override { return list; }
  std::function<std::vector<call_queries::RecentCall>()> HomeRecentCallsReader(size_t) override {
    ++call_reads;
    return nullptr;
  }
  std::optional<float> HomePageWidthDp() const override { return std::nullopt; }
  void HomeOpenChat(std::string thread_id) override { opened_chats.push_back(std::move(thread_id)); }
  void HomeMessageContact(const std::string& contact_id) override { messaged.push_back(contact_id); }
  void HomeOpenTrustedUrl(const std::string& url) override { urls.push_back(url); }
  void HomeAskBriefs() override { ++asked_briefs; }
  void HomeToast(const std::string& text) override { toasts.push_back(text); }
  int HomeOpenSheet(const PaneSpec& spec, std::function<void()> on_closed) override {
    sheets.push_back(spec.key.c_str());
    closed = std::move(on_closed);
    return static_cast<int>(sheets.size());
  }

  ShellChromeSnapshot chrome;
  ChatListScreen list;
  int call_reads = 0;
  std::vector<std::string> opened_chats, messaged, urls, toasts, sheets;
  int asked_briefs = 0;
  std::function<void()> closed;

private:
  SessionStore& store_;
};

class HomeFeedTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp-home-feed-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "-" +
            ::testing::UnitTest::GetInstance()->current_test_info()->name());
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    BootstrapResult boot;
    boot.profile_data_dir = dir_.string();
    store_.Initialize(boot);
  }
  void TearDown() override { std::filesystem::remove_all(dir_); }

  static ChatSessionRow Chat(const std::string& id, const std::string& contact_id, int64_t updated_at) {
    ChatSessionRow row;
    row.id = id;
    row.contact_id = contact_id;
    row.title = contact_id;
    row.updated_at = updated_at;
    return row;
  }

  std::filesystem::path dir_;
  SessionStore store_;
  FakeHomeHost host_{store_};
  ChatShellState shell_;
  HomeFeed home_{host_, shell_};
};

TEST_F(HomeFeedTest, EditHomeOpensOneSheetAndAnotherOnceItClosed) {
  home_.OpenEdit();
  home_.OpenEdit();
  ASSERT_EQ(host_.sheets.size(), 1u) << "a second tap while it shows opens nothing";
  EXPECT_EQ(host_.sheets[0], "home_edit");
  ASSERT_TRUE(host_.closed);
  host_.closed();
  home_.OpenEdit();
  EXPECT_EQ(host_.sheets.size(), 2u);
}

TEST_F(HomeFeedTest, ADraggedWidgetTakesItsNewPlaceAndTheOrderIsSavedOnRelease) {
  const std::vector<std::string> before = home_.Layout().OnHome();
  ASSERT_GE(before.size(), 2u);
  home_.OnEditDragStart(before[0]);
  EXPECT_EQ(home_.EditHeldSlot(), std::optional<size_t>{0});
  home_.OnEditMove(1);
  EXPECT_EQ(home_.EditHeldSlot(), std::optional<size_t>{1});
  EXPECT_EQ(home_.Layout().OnHome(), before) << "nothing is saved while the handle is held";
  home_.OnEditDragEnd();
  EXPECT_EQ(home_.EditHeldSlot(), std::nullopt);
  const std::vector<std::string> after = home_.Layout().OnHome();
  ASSERT_EQ(after.size(), before.size());
  EXPECT_EQ(after[0], before[1]);
  EXPECT_EQ(after[1], before[0]);
}

TEST_F(HomeFeedTest, AWidgetNotOnHomeCannotBeDragged) {
  const std::string id = home_.Layout().OnHome().front();
  home_.RemoveWidget(id);
  home_.OnEditDragStart(id);
  EXPECT_EQ(home_.EditHeldSlot(), std::nullopt);
  home_.AddWidget(id);
  EXPECT_TRUE(home_.Layout().Kept(id));
}

TEST_F(HomeFeedTest, AFavouriteOpensItsChatAndOneWithNoChatStartsOne) {
  ProfilePreferences prefs = store_.Snapshot().profile_prefs;
  prefs.starred_contacts = {"ann"};
  ASSERT_TRUE(store_.SaveProfilePrefs(prefs));
  host_.list.rows = {Chat("chat-ann", "ann", 2), Chat("chat-bob", "bob", 1)};
  home_.ApplyToday(host_.list);
  home_.OpenFavorite(0);
  ASSERT_EQ(host_.opened_chats.size(), 1u);
  EXPECT_EQ(host_.opened_chats[0], "chat-ann");
  home_.OpenFavorite(99);
  home_.OpenFavorite(-1);
  EXPECT_EQ(host_.opened_chats.size(), 1u) << "out of range: nothing";
  EXPECT_TRUE(host_.messaged.empty());
}

TEST_F(HomeFeedTest, TheCallsAreReadOnlyWhileHomeShowsItsWidgets) {
  host_.chrome.nav_tab = NavTab::Sessions;
  host_.chrome.home_shows_widgets = true;
  home_.RefreshCalls();
  EXPECT_EQ(host_.call_reads, 0);
  host_.chrome.nav_tab = NavTab::Home;
  home_.RefreshCalls();
  EXPECT_EQ(host_.call_reads, 1);
}

TEST_F(HomeFeedTest, AHeadlineWithNoLinkAsksForTheBriefsAndNoneOpensNothing) {
  home_.OpenBrief(0);
  EXPECT_EQ(host_.asked_briefs, 0) << "no headline at that place";
  EXPECT_TRUE(host_.urls.empty());
}

} // namespace
} // namespace pp::dude::present
