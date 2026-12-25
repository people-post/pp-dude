// The phone's group info page (DEV/PLAN-ui-batch8-group-pages.md 1): a group chat's title pushes it over the chat (the
// small menu stays for direct chats and the desktop); its rows follow ChatPresenter's screen; its buttons run the chat's
// existing actions; it goes when it is popped or the chat is left.
#include "i18n/LocalizationService.h"
#include "present/chat/GroupInfoPage.h"
#include "view/ViewCatalog.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

std::string ReadAsset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

GroupMemberRow Row(const std::string& identity, const std::string& title, const bool owner = false) {
  GroupMemberRow row;
  row.identity = identity;
  row.title = title;
  row.is_owner = owner;
  return row;
}

class FakeHost : public GroupInfoPageHost {
public:
  GroupInfoScreen screen;
  std::vector<PaneSpec> pushed;
  std::vector<int> open_pages;
  std::vector<std::string> calls;
  bool on_another_tab = false; // the page waits on a tab left (projects/nav-stacks NV002)

  GroupInfoScreen GroupInfoRead(const std::string& thread_id) override {
    calls.push_back("read:" + thread_id);
    return screen.thread_id == thread_id ? screen : GroupInfoScreen{};
  }
  int GroupInfoPushPage(const PaneSpec& spec) override {
    pushed.push_back(spec);
    open_pages.push_back(static_cast<int>(pushed.size()));
    return open_pages.back();
  }
  void GroupInfoClosePage(const int page_id) override {
    calls.push_back("close:" + std::to_string(page_id));
    std::erase(open_pages, page_id);
  }
  bool GroupInfoPageOpen(const int page_id) const override {
    return std::find(open_pages.begin(), open_pages.end(), page_id) != open_pages.end();
  }
  bool GroupInfoPageShown(const int page_id) const override { return GroupInfoPageOpen(page_id) && !on_another_tab; }
  void GroupInfoCall(const std::string& t, const bool video) override {
    calls.push_back(std::string(video ? "video:" : "voice:") + t);
  }
  void GroupInfoMute(const std::string& t, const bool muted) override {
    calls.push_back(std::string(muted ? "mute_menu_with_unmute:" : "mute_menu:") + t);
  }
  void GroupInfoRename(const std::string& t, const bool everyone) override {
    calls.push_back(std::string(everyone ? "rename_everyone:" : "rename_me:") + t);
  }
  void GroupInfoRestoreName(const std::string& t) override { calls.push_back("restore:" + t); }
  void GroupInfoViewAll(const std::string& t) override { calls.push_back("view_all:" + t); }
  void GroupInfoAddMember(const std::string& t) override { calls.push_back("add:" + t); }
  void GroupInfoChoosePreset(const std::string& g, const GroupPreset current) override {
    calls.push_back(std::string("preset:") + g + (current == GroupPreset::Managed ? ":managed" : ":open"));
  }
  void GroupInfoTapMember(const std::string& t, const std::string& id) override {
    calls.push_back("member:" + t + ":" + id);
  }
  void GroupInfoLeave(const std::string& t) override { calls.push_back("leave:" + t); }
  void GroupInfoDissolve(const std::string& g) override { calls.push_back("dissolve:" + g); }
  void GroupInfoInviteLink(const std::string& g) override { calls.push_back("invite_link:" + g); }
  void GroupInfoRevokeLink(const std::string& g, const std::string& link) override {
    calls.push_back("revoke_link:" + g + ":" + link);
  }

  bool Called(const std::string& call) const { return std::find(calls.begin(), calls.end(), call) != calls.end(); }
};

GroupInfoFacts Facts(const bool owner) {
  GroupInfoFacts facts;
  facts.thread_id = "t1";
  facts.group_id = "g1";
  facts.title = "Weekend hike";
  facts.is_owner = owner;
  facts.self_identity = "acct:me";
  facts.members = {Row("acct:me", "You", owner), Row("acct:a", "Ann"), Row("acct:o", "Olga", !owner)};
  return facts;
}

class GroupInfoPageTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() { ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR)); }

  FakeHost host;
  GroupInfoPage page{host};
};

TEST_F(GroupInfoPageTest, PushedAsAPageOverTheChat) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  ASSERT_EQ(host.pushed.size(), 1u);
  EXPECT_EQ(host.pushed[0].key, "group_info");
  EXPECT_FALSE(host.pushed[0].page_sheet) << "a place, not a task: pushed, its back returns to the chat";
  EXPECT_EQ(ViewCatalog::ResolvePath("group_info"), "views/group_info.rml");
  // Opening it again does not push a second one.
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_EQ(host.pushed.size(), 1u);
}

TEST_F(GroupInfoPageTest, NothingForAChatThatIsNotAGroup) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  EXPECT_FALSE(page.Open("direct-1"));
  EXPECT_TRUE(host.pushed.empty());
}

TEST_F(GroupInfoPageTest, TheViewCountsAndTagsMembers) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/false));
  ASSERT_TRUE(page.Open("t1"));
  const GroupInfoView& view = page.View();
  EXPECT_EQ(std::string(view.title.c_str()), "Weekend hike");
  EXPECT_EQ(std::string(view.count_label.c_str()), Tr("group_info.people", {{"count", "3"}}));
  EXPECT_EQ(std::string(view.view_all_label.c_str()), Tr("group_info.view_all", {{"count", "3"}}));
  ASSERT_EQ(view.members.size(), 3u);
  EXPECT_EQ(std::string(view.members[0].title.c_str()), "Olga");
  EXPECT_TRUE(view.members[0].owner);
  EXPECT_FALSE(view.members[0].self);
  const auto me = std::find_if(view.members.begin(), view.members.end(),
                               [](const GroupInfoMemberRow& row) { return row.identity == "acct:me"; });
  ASSERT_NE(me, view.members.end());
  EXPECT_TRUE(me->self);
  EXPECT_TRUE(view.show_add_member) << "Open: a member adds people (G019)";
  EXPECT_FALSE(view.show_dissolve);
}

TEST_F(GroupInfoPageTest, ButtonsRunTheChatsOwnActions) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  page.Call(false);
  page.Call(true);
  page.Mute();
  page.Rename();
  page.ViewAll();
  page.AddMember();
  page.TapMember("acct:a");
  page.Leave();
  page.Dissolve();
  for (const char* call : {"voice:t1", "video:t1", "mute_menu:t1", "rename_everyone:t1", "view_all:t1", "add:t1",
                           "member:t1:acct:a", "leave:t1", "dissolve:g1"}) {
    EXPECT_TRUE(host.Called(call)) << call;
  }
}

TEST_F(GroupInfoPageTest, WhoRenamesForEveryoneCanStillRenameForThemselves) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_TRUE(page.View().show_rename_for_me);
  page.RenameForMe();
  EXPECT_TRUE(host.Called("rename_me:t1"));
  EXPECT_FALSE(host.Called("rename_everyone:t1"));
}

TEST_F(GroupInfoPageTest, OurOwnRowDoesNothing) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  page.TapMember("acct:me");
  EXPECT_FALSE(host.Called("member:t1:acct:me"));
}

TEST_F(GroupInfoPageTest, AManagedGroupsMemberRenamesForThemselvesAndHasNoOwnerButtons) {
  GroupInfoFacts facts = Facts(/*owner=*/false);
  facts.preset = GroupPreset::Managed; // G017: Open would let a member add people and rename for everyone
  facts.has_local_title = true;
  host.screen = BuildGroupInfoScreen(facts);
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_TRUE(page.View().show_restore_name);
  EXPECT_FALSE(page.View().show_rename_for_me) << "the Name row is their own name for it";
  page.RenameForMe();
  EXPECT_FALSE(host.Called("rename_me:t1")) << "no second row to tap";
  page.Rename();
  page.RestoreName();
  page.AddMember();
  page.Dissolve();
  EXPECT_TRUE(host.Called("rename_me:t1"));
  EXPECT_TRUE(host.Called("restore:t1"));
  EXPECT_FALSE(host.Called("add:t1"));
  EXPECT_FALSE(host.Called("dissolve:g1"));
  EXPECT_TRUE(page.View().show_preset) << "everyone reads who can add people";
  EXPECT_FALSE(page.View().preset_editable);
  page.ChoosePreset();
  EXPECT_FALSE(host.Called("preset:g1:managed")) << "only the owner switches it";
}

// G017: the owner's preset row opens the choice, with the current value.
TEST_F(GroupInfoPageTest, TheOwnerSwitchesWhoCanAddPeople) {
  GroupInfoFacts facts = Facts(/*owner=*/true);
  facts.preset = GroupPreset::Managed;
  host.screen = BuildGroupInfoScreen(facts);
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_TRUE(page.View().preset_editable);
  EXPECT_EQ(std::string(page.View().preset_label.c_str()), Tr("group_info.preset_managed"));
  page.ChoosePreset();
  EXPECT_TRUE(host.Called("preset:g1:managed"));
}

// #120: each choice of the owner's picker says in one line what it allows.
TEST_F(GroupInfoPageTest, TheCopyOfEachPresetChoiceExplainsWhatItAllows) {
  const std::string open = Tr("group_info.preset_open_detail");
  const std::string managed = Tr("group_info.preset_managed_detail");
  EXPECT_NE(open, "group_info.preset_open_detail");
  EXPECT_NE(managed, "group_info.preset_managed_detail");
  EXPECT_NE(open, managed);
}

// G019: an Open group's member adds people and renames for everyone from the page.
TEST_F(GroupInfoPageTest, AnOpenGroupsMemberAddsAndRenamesForEveryone) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/false));
  ASSERT_TRUE(page.Open("t1"));
  page.Rename();
  page.AddMember();
  EXPECT_TRUE(host.Called("rename_everyone:t1"));
  EXPECT_TRUE(host.Called("add:t1"));
}

// G021: "Invite link…" opens our link's sheet; the owner's list of live links revokes one, a member sees no list.
TEST_F(GroupInfoPageTest, TheInviteLinkRowAndTheOwnersLinksWithRevoke) {
  GroupInfoFacts facts = Facts(/*owner=*/true);
  facts.now_ms = 1'000'000;
  facts.links = {{.link_id = "l1", .maker = "acct:a", .expires_at = 1'000'000 + 3 * 86'400'000LL, .can_revoke = true}};
  host.screen = BuildGroupInfoScreen(facts);
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_TRUE(page.View().show_invite_link);
  ASSERT_TRUE(page.View().show_links);
  ASSERT_EQ(page.View().links.size(), 1u);
  EXPECT_EQ(std::string(page.View().links[0].label.c_str()), Tr("group_link.someones", {{"name", "Ann"}}));
  page.InviteLink();
  EXPECT_TRUE(host.Called("invite_link:g1"));
  page.RevokeLink("l1");
  EXPECT_TRUE(host.Called("revoke_link:g1:l1"));
  page.RevokeLink("not-listed");
  EXPECT_FALSE(host.Called("revoke_link:g1:not-listed"));

  facts = Facts(/*owner=*/false);
  facts.links = {{.link_id = "l1", .maker = "acct:a", .expires_at = 2'000'000, .can_revoke = false}};
  host.screen = BuildGroupInfoScreen(facts);
  page.Refresh();
  EXPECT_TRUE(page.View().show_invite_link) << "an open group's member makes links";
  EXPECT_FALSE(page.View().show_links) << "only the owner and admins see the group's links";
}

TEST_F(GroupInfoPageTest, MuteShowsItsStateAndOffersUnmuteWhenOn) {
  GroupInfoFacts facts = Facts(/*owner=*/false);
  host.screen = BuildGroupInfoScreen(facts);
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_FALSE(page.View().muted);
  facts.muted = true;
  host.screen = BuildGroupInfoScreen(facts);
  page.Refresh();
  EXPECT_TRUE(page.View().muted);
  page.Mute();
  EXPECT_TRUE(host.Called("mute_menu_with_unmute:t1"));
}

TEST_F(GroupInfoPageTest, ADissolvedGroupShowsItsNameMuteAndOurOwnName) {
  GroupInfoFacts facts = Facts(/*owner=*/true);
  facts.dissolved = true;
  facts.has_local_title = true;
  host.screen = BuildGroupInfoScreen(facts);
  ASSERT_TRUE(page.Open("t1"));
  const GroupInfoView& view = page.View();
  EXPECT_TRUE(view.dissolved);
  EXPECT_EQ(std::string(view.count_label.c_str()), "");
  EXPECT_FALSE(view.show_members);
  EXPECT_FALSE(view.show_calls);
  EXPECT_TRUE(view.show_rename);
  EXPECT_FALSE(view.show_rename_for_me);
  EXPECT_TRUE(view.show_restore_name);
  EXPECT_FALSE(view.show_add_member);
  EXPECT_FALSE(view.show_leave);
  EXPECT_FALSE(view.show_dissolve);
  EXPECT_TRUE(view.members.empty());
  page.Rename();
  page.RestoreName();
  EXPECT_TRUE(host.Called("rename_me:t1")) << "named for ourselves, an ended group too";
  EXPECT_TRUE(host.Called("restore:t1"));
  page.Call(false);
  page.Leave();
  EXPECT_FALSE(host.Called("voice:t1"));
  EXPECT_FALSE(host.Called("leave:t1"));
}

TEST_F(GroupInfoPageTest, PoppedByItsBackItForgetsItsPage) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  host.open_pages.clear(); // its back, the edge swipe or the system back
  page.Tick("t1", std::chrono::steady_clock::now());
  EXPECT_FALSE(page.IsOpen());
  ASSERT_TRUE(page.Open("t1"));
  EXPECT_EQ(host.pushed.size(), 2u);
}

TEST_F(GroupInfoPageTest, LeavingTheChatPopsThePage) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  page.Tick("t1", std::chrono::steady_clock::now());
  EXPECT_TRUE(page.IsOpen());
  page.Tick("direct-9", std::chrono::steady_clock::now()); // "Message" from a member opened another chat
  EXPECT_FALSE(page.IsOpen());
  EXPECT_TRUE(host.open_pages.empty());
}

TEST_F(GroupInfoPageTest, ATabLeftKeepsThePageWithItsChat) {
  host.screen = BuildGroupInfoScreen(Facts(/*owner=*/true));
  ASSERT_TRUE(page.Open("t1"));
  host.on_another_tab = true; // the AI tab shows its own chat: the chat model holds another thread for now
  page.Tick("ai-1", std::chrono::steady_clock::now());
  EXPECT_TRUE(page.IsOpen());
  EXPECT_EQ(host.open_pages.size(), 1u);
  host.on_another_tab = false; // back on Chats: the group's chat is in the model again
  page.Tick("t1", std::chrono::steady_clock::now());
  EXPECT_TRUE(page.IsOpen());
}

TEST(GroupInfoViewTest, TheMarkupUsesTheContactPagesBarCardsAndRows) {
  const std::string rml = ReadAsset("views/group_info.rml");
  // No title row of its own: the pushed page's bar (only the back arrow) hides as it scrolls, as the contact page's.
  EXPECT_EQ(rml.find("sheet-header"), std::string::npos);
  for (const char* part :
       {"nav-bar-scroll", "data-model=\"group_info\"", "class=\"cd-card", "class=\"cd-row cd-row--danger\"",
        "data-event-click=\"group_info_leave()\"", "data-event-click=\"group_info_dissolve()\"",
        "group_info_member(member.identity)", "data-class-cd-act--on=\"muted\""}) {
    EXPECT_NE(rml.find(part), std::string::npos) << part;
  }
  // Colours come from the theme: none written in the view.
  EXPECT_EQ(rml.find('#'), std::string::npos);
}

} // namespace
} // namespace pp::dude::present
