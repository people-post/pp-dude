// The people picker's "choose and return" mode (DEV/PLAN-message-forward-text.md, step 3): the "Forward to" list is the
// presenter's (ChatPresenter::ForwardTargets) shown by the real PeoplePickerController, whose ports are fakes. The
// picker's other uses (a free pick, a chat with someone) are checked to behave as before.
#include "present/contacts/PeoplePickerController.h"

#include "present/ChatPresenter.h"
#include "present/MessageForward.h"
#include "view/ViewSystem.h"
#include "core/directory/DirectoryWords.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace pp::dude::present {

/** The picker's private state, read and driven the way a tap would. */
class PeoplePickerControllerTestAccess {
public:
  struct Row {
    std::string id;
    std::string title;
    bool selected;
    bool disabled;
  };
  static std::vector<Row> Rows(const PeoplePickerController& picker) {
    std::vector<Row> rows;
    for (const PeoplePickerController::PickerRow& row : picker.view().rows) {
      rows.push_back({row.id.c_str(), row.title.c_str(), row.selected, row.disabled});
    }
    return rows;
  }
  static std::vector<std::string> Ids(const PeoplePickerController& picker) {
    std::vector<std::string> ids;
    for (const Row& row : Rows(picker)) {
      ids.push_back(row.id);
    }
    return ids;
  }
  static void Tap(PeoplePickerController& picker, const std::string& id) { picker.OnToggleContact(id); }
  static void Confirm(PeoplePickerController& picker) { picker.OnConfirm(); }
  static void Cancel(PeoplePickerController& picker) { picker.OnCancel(); }
  static void GroupChanged(PeoplePickerController& picker, const std::string& group_id) {
    picker.OnGroupChanged(group_id); // what GroupMemberActions tells after a re-invite, a role or a removal
  }
  static bool ConfirmEnabled(const PeoplePickerController& picker) { return picker.view().cta_enabled; }
  static std::string ConfirmLabel(const PeoplePickerController& picker) { return picker.view().cta_label.c_str(); }
  static std::string Title(const PeoplePickerController& picker) { return picker.view().title.c_str(); }
  static std::string Preview(const PeoplePickerController& picker) {
    return picker.view().show_preview ? picker.view().preview_text.c_str() : "";
  }
  static std::string Refusal(const PeoplePickerController& picker) { return picker.view().choose_refusal.c_str(); }
  static std::string Note(const PeoplePickerController& picker) { return picker.view().preview_note.c_str(); }
  static size_t Tiles(const PeoplePickerController& picker) { return picker.view().preview_items.size(); }
  static bool TileGrey(const PeoplePickerController& picker, const size_t i) {
    return picker.view().preview_items[i].grey;
  }
  static std::string TileThumb(const PeoplePickerController& picker, const size_t i) {
    return picker.view().preview_items[i].thumb.c_str();
  }
  static void Search(PeoplePickerController& picker, const std::string& query) {
    picker.view().search_query = query.c_str();
    picker.OnSearchChanged();
  }
  /** The member list's own "Add members" button. */
  static void AddMembers(PeoplePickerController& picker) { picker.OpenForGroupAddMember(); }
  /** Create, on the page naming a new group. */
  static void Create(PeoplePickerController& picker) { picker.OnCreateGroup(); }
  static std::string GroupTitle(const PeoplePickerController& picker) { return picker.view().group_title.c_str(); }
  static size_t MembersNamed(const PeoplePickerController& picker) { return picker.view().member_summary.size(); }
};

namespace {

using Access = PeoplePickerControllerTestAccess;

ForwardTargetFacts Facts() {
  ForwardTargetFacts facts;
  facts.saved_contact = true;
  facts.my_account = "acct-me";
  facts.support_account = "acct-support";
  return facts;
}

ForwardCandidate Person(const std::string& thread, const std::string& contact, const std::string& title,
                        const std::string& peer, const int64_t updated_at) {
  ForwardCandidate candidate;
  candidate.thread.id = thread;
  candidate.thread.kind = ThreadKind::Direct;
  candidate.thread.peer_identity_value = peer;
  candidate.thread.updated_at = updated_at;
  candidate.contact_id = contact;
  candidate.title = title;
  candidate.facts = Facts();
  return candidate;
}

ForwardCandidate GroupChat(const std::string& thread, const std::string& title, const bool in_group,
                           const int64_t updated_at) {
  ForwardCandidate candidate;
  candidate.thread.id = thread;
  candidate.thread.kind = ThreadKind::Group;
  candidate.thread.group_id = "g-" + thread;
  candidate.thread.updated_at = updated_at;
  candidate.title = title;
  candidate.facts.in_group = in_group;
  return candidate;
}

class PeoplePickerChooseTest : public ::testing::Test {
protected:
  PeoplePickerChooseTest() {
    MessagingContactsPorts contacts;
    contacts.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      view.messaging_ready = false;
      return view;
    };
    contacts.find_or_create_direct_thread = [this](const std::string&, ThreadChannel) {
      ++direct_thread_calls;
      return Roe<Thread>::error(Error("not in this test"));
    };
    picker.BindContactsPorts(contacts);
    MessagingPeoplePickerPorts picker_ports;
    picker_ports.create_group = [this](const std::string&, const std::vector<std::string>&) {
      ++group_calls;
      return Roe<Thread>::error(Error("not in this test"));
    };
    picker_ports.invite_members_async = [this](const std::string&, std::vector<std::string>,
                                               std::function<void(GroupInviteBatchResult)>) { ++invite_calls; };
    picker.BindPickerPorts(picker_ports);
    ShellNavigationPorts navigation;
    navigation.push_layer = [this](const PaneSpec& spec) {
      layers.push_back(spec.key);
      ++open_layers;
      return ++next_layer;
    };
    navigation.push_page = [this](const PaneSpec& spec) {
      pages.push_back(spec.key);
      return static_cast<int>(pages.size());
    };
    navigation.close_layer = [this](int) { --open_layers; };
    picker.BindShellNavigation(navigation);
    ShellFeedbackPorts feedback;
    feedback.show_toast = [this](const std::string& message, ToastDuration) { pills.push_back(message); };
    picker.BindShellFeedback(feedback);

    presenter.SetForwardPortsForTest(Ports());
  }

  ForwardPorts Ports() {
    ForwardPorts ports;
    ports.candidates = [this]() { return candidates; };
    ports.target_of = [this](const std::string& thread) {
      for (const ForwardCandidate& candidate : candidates) {
        if (candidate.thread.id == thread) {
          return ClassifyForwardTarget(candidate.thread, candidate.facts);
        }
      }
      return ForwardTargetKind::Unavailable;
    };
    return ports;
  }

  PeoplePickerChooseOptions Options() {
    PeoplePickerChooseOptions options;
    options.title = "Forward to";
    options.send_label = "Send";
    options.preview = "hello there";
    options.limit_message = "Up to 3 chats";
    options.max_targets = kMaxForwardTargets;
    options.list = [this]() { return presenter.ForwardTargets(); };
    return options;
  }

  void Open() {
    picker.OpenForResult(
        Options(), [this](std::vector<ForwardTarget> chosen) { returned = std::move(chosen); },
        [this]() { ++cancelled; });
  }

  std::vector<std::string> ChosenKeys() const {
    std::vector<std::string> keys;
    for (const ForwardTarget& target : returned) {
      keys.push_back(target.Key());
    }
    return keys;
  }

  PeoplePickerController picker;
  ChatPresenter presenter;
  std::vector<ForwardCandidate> candidates;
  std::vector<ForwardTarget> returned;
  std::vector<std::string> pills;
  std::vector<std::string> layers;
  std::vector<std::string> pages; // the keys of the pages pushed
  int open_layers = 0;
  int next_layer = 0;
  int cancelled = 0;
  int direct_thread_calls = 0;
  int group_calls = 0;
  int invite_calls = 0;
  std::string last_direct;
};

TEST_F(PeoplePickerChooseTest, SendIsGreyWithTheHostsReasonShowingWhileALimitIsBroken) {
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 30), Person("t-cy", "cy", "Cy", "acct-cy", 20)};
  PeoplePickerChooseOptions options = Options();
  options.preview = "3 messages";
  options.preview_note = "1 aren't on this device and won't be forwarded";
  options.preview_items = {{"photo", "/scratch/0.jpg", false, ""}, {"file", "", true, "a.pdf"}};
  options.refusal = [](const size_t chats) {
    return chats >= 2 ? std::string("Pick fewer items or fewer chats") : std::string();
  };
  picker.OpenForResult(
      options, [this](std::vector<ForwardTarget> chosen) { returned = std::move(chosen); }, [this]() { ++cancelled; });
  EXPECT_EQ(Access::Tiles(picker), 2u);
  EXPECT_EQ(Access::TileThumb(picker, 0), "/scratch/0.jpg");
  EXPECT_TRUE(Access::TileGrey(picker, 1)) << "a file this device does not hold is dimmed";
  EXPECT_EQ(Access::Note(picker), "1 aren't on this device and won't be forwarded");
  EXPECT_EQ(Access::Refusal(picker), "") << "nothing broken with no chat chosen";

  Access::Tap(picker, "t-bob");
  EXPECT_TRUE(Access::ConfirmEnabled(picker)) << "one chat is fine";
  EXPECT_EQ(Access::Refusal(picker), "");
  Access::Tap(picker, "t-cy");
  EXPECT_FALSE(Access::ConfirmEnabled(picker)) << "two chats break the limit: Send is off";
  EXPECT_EQ(Access::Refusal(picker), "Pick fewer items or fewer chats");
  Access::Confirm(picker);
  EXPECT_TRUE(returned.empty()) << "a tap on the greyed button hands nothing back";
  EXPECT_EQ(open_layers, 1);
  Access::Tap(picker, "t-cy");
  EXPECT_TRUE(Access::ConfirmEnabled(picker)) << "and it comes back when the reason goes";
  EXPECT_EQ(Access::Refusal(picker), "");
}

TEST_F(PeoplePickerChooseTest, ThePickerInChooseModeReturnsTargetsAndRunsNoInvite) {
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 30), Person("t-cy", "cy", "Cy", "acct-cy", 20),
                GroupChat("t-club", "Club", true, 10)};
  Open();
  EXPECT_EQ(open_layers, 1);
  EXPECT_EQ(layers, std::vector<std::string>{"people_picker"}) << "a task: a sheet";
  EXPECT_TRUE(pages.empty());
  EXPECT_EQ(Access::Title(picker), "Forward to");
  EXPECT_EQ(Access::Preview(picker), "hello there");
  EXPECT_FALSE(Access::ConfirmEnabled(picker)) << "nothing ticked yet";
  EXPECT_EQ(Access::ConfirmLabel(picker), "Send") << "the same word, greyed";

  Access::Tap(picker, "t-club");
  Access::Tap(picker, "t-bob");
  EXPECT_TRUE(Access::ConfirmEnabled(picker));
  Access::Confirm(picker);

  EXPECT_EQ(open_layers, 0) << "the picker closes, then hands the choice back";
  EXPECT_EQ(ChosenKeys(), (std::vector<std::string>{"t-bob", "t-club"})) << "in the list's order";
  EXPECT_EQ(invite_calls, 0);
  EXPECT_EQ(group_calls, 0);
  EXPECT_EQ(direct_thread_calls, 0) << "nothing was opened, invited or created";
  EXPECT_EQ(cancelled, 0);
}

TEST_F(PeoplePickerChooseTest, APickerThatCannotOpenAnswersCancelAndOpensNothing) {
  MessagingContactsPorts down;
  down.snapshot = []() { return MessagingView{}; }; // messaging not initialized
  picker.BindContactsPorts(down);
  Open();
  EXPECT_EQ(open_layers, 0);
  EXPECT_EQ(cancelled, 1) << "the caller is told, or its Forward button stays dead";
  EXPECT_TRUE(returned.empty());
}

TEST_F(PeoplePickerChooseTest, ClosingItWithoutChoosingRunsCancelAndNotDone) {
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 30)};
  Open();
  Access::Tap(picker, "t-bob");
  Access::Cancel(picker);
  EXPECT_EQ(open_layers, 0);
  EXPECT_EQ(cancelled, 1);
  EXPECT_TRUE(returned.empty());
}

TEST_F(PeoplePickerChooseTest, TheHostClosingItRunsNeitherDoneNorCancel) {
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 30)};
  Open();
  Access::Tap(picker, "t-bob");
  picker.Close(); // a lock or a sign-out
  EXPECT_EQ(open_layers, 0);
  EXPECT_EQ(cancelled, 0);
  EXPECT_TRUE(returned.empty());
}

TEST_F(PeoplePickerChooseTest, ChooseModeListsRecentChatsThenContactsThenGroupsOnce) {
  for (int i = 0; i < 9; ++i) { // nine chats: the eight newest lead, the oldest is a person further down
    candidates.push_back(Person("t" + std::to_string(i), "c" + std::to_string(i), "P" + std::to_string(i),
                                "acct-" + std::to_string(i), 100 + i));
  }
  ForwardCandidate nochat = Person("", "c-new", "Zed", "acct-zed", 0); // a contact with no chat yet
  candidates.push_back(nochat);
  ForwardCandidate again = Person("", "c8", "P8 again", "acct-8", 0); // c8 has a chat: not listed twice
  candidates.push_back(again);
  candidates.push_back(GroupChat("g-old", "Old club", true, 5));
  Open();
  EXPECT_EQ(Access::Ids(picker),
            (std::vector<std::string>{"t8", "t7", "t6", "t5", "t4", "t3", "t2", "t1", "t0", "contact:c-new", "g-old"}));
}

TEST_F(PeoplePickerChooseTest, ChooseModeListsNoAiThreadNoSupportThreadAndNotMyself) {
  ForwardCandidate ai;
  ai.thread.id = "t-ai";
  ai.thread.kind = ThreadKind::Ai;
  ai.thread.updated_at = 99;
  ai.title = "New chat";
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 1), ai,
                Person("t-support", "support", "PP support", "acct-support", 50),
                Person("t-me", "me", "Me", "acct-me", 60)};
  Open();
  EXPECT_EQ(Access::Ids(picker), (std::vector<std::string>{"t-bob"}));
}

TEST_F(PeoplePickerChooseTest, BlockedPeopleAndGroupsICannotWriteToAreNotListed) {
  ForwardCandidate blocked = Person("t-bad", "bad", "Bad", "acct-bad", 5);
  blocked.facts.blocked = true;
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 1), blocked, GroupChat("t-left", "Left club", false, 7),
                GroupChat("t-club", "Club", true, 3)};
  ForwardCandidate ended = GroupChat("t-ended", "Ended club", true, 4);
  ended.facts.group_dissolved = true;
  candidates.push_back(ended);
  Open();
  EXPECT_EQ(Access::Ids(picker), (std::vector<std::string>{"t-club", "t-bob"}));
}

TEST_F(PeoplePickerChooseTest, TheSourceChatIsListedAndCanBeChosen) {
  candidates = {Person("t-src", "src", "The chat I am in", "acct-src", 100),
                Person("t-bob", "bob", "Bob", "acct-bob", 1)};
  Open();
  ASSERT_EQ(Access::Ids(picker).front(), "t-src");
  Access::Tap(picker, "t-src");
  Access::Confirm(picker);
  EXPECT_EQ(ChosenKeys(), (std::vector<std::string>{"t-src"}));
}

TEST_F(PeoplePickerChooseTest, TheFourthTargetCannotBeChosenAndThePillSaysWhy) {
  for (int i = 0; i < 4; ++i) {
    candidates.push_back(Person("t" + std::to_string(i), "c" + std::to_string(i), "P" + std::to_string(i),
                                "acct-" + std::to_string(i), 100 - i));
  }
  Open();
  for (int i = 0; i < 3; ++i) {
    Access::Tap(picker, "t" + std::to_string(i));
  }
  EXPECT_TRUE(pills.empty());
  const auto rows = Access::Rows(picker);
  ASSERT_EQ(rows.size(), 4u);
  EXPECT_TRUE(rows[3].disabled) << "the fourth is greyed";
  EXPECT_FALSE(rows[0].disabled);
  Access::Tap(picker, "t3");
  EXPECT_EQ(pills, (std::vector<std::string>{"Up to 3 chats"}));
  EXPECT_FALSE(Access::Rows(picker)[3].selected);
  Access::Tap(picker, "t0"); // one taken off, the fourth can be chosen
  EXPECT_FALSE(Access::Rows(picker)[3].disabled);
  Access::Tap(picker, "t3");
  Access::Confirm(picker);
  EXPECT_EQ(returned.size(), 3u);
}

TEST_F(PeoplePickerChooseTest, SearchNarrowsTheListAndKeepsWhatIsTicked) {
  candidates = {Person("t-bob", "bob", "Bob", "acct-bob", 3), Person("t-cy", "cy", "Cy", "acct-cy", 2)};
  Open();
  Access::Tap(picker, "t-bob");
  Access::Search(picker, "cy");
  EXPECT_EQ(Access::Ids(picker), (std::vector<std::string>{"t-cy"}));
  Access::Search(picker, "");
  EXPECT_TRUE(Access::Rows(picker)[0].selected);
  Access::Confirm(picker);
  EXPECT_EQ(ChosenKeys(), (std::vector<std::string>{"t-bob"}));
}

// The picker's other uses are as before: a free pick of one person still starts a chat with them, and lists contacts.
TEST_F(PeoplePickerChooseTest, TheFreePickStillListsContactsAndMessagesOne) {
  Contact contact;
  contact.id = "c-ann";
  contact.display_name = "Ann";
  contact.ids.push_back(core::ContactId{core::ContactIdKind::Account, "acct-ann", true});
  MessagingContactsPorts contacts;
  contacts.snapshot = []() {
    MessagingView view;
    view.initialized = true;
    return view;
  };
  contacts.list_contacts = [contact]() { return Roe<std::vector<Contact>>(std::vector<Contact>{contact}); };
  contacts.get_contact = [contact](const std::string&) {
    return Roe<std::optional<Contact>>(std::optional<Contact>(contact));
  };
  contacts.find_or_create_direct_thread = [this](const std::string& id, ThreadChannel) {
    ++direct_thread_calls;
    last_direct = id;
    return Roe<Thread>::error(Error("stop here"));
  };
  picker.BindContactsPorts(contacts);
  picker.OpenFree();
  EXPECT_EQ(pages, std::vector<std::string>{"people_picker"}) << "a new group's pick: a page, not a sheet";
  EXPECT_TRUE(layers.empty());
  EXPECT_EQ(Access::Ids(picker), (std::vector<std::string>{"c-ann"}));
  EXPECT_FALSE(Access::ConfirmEnabled(picker));
  Access::Tap(picker, "c-ann");
  EXPECT_TRUE(Access::ConfirmEnabled(picker));
  Access::Confirm(picker);
  EXPECT_EQ(direct_thread_calls, 1);
  EXPECT_EQ(last_direct, "c-ann");
  EXPECT_TRUE(returned.empty()) << "no choose-mode callback in the old uses";
}

// The group's member list and its Add members are places of the group's: on phones they are pages pushed over where the
// user is (the group's info, the chat), not sheets stacked on sheets. Add members is pushed over the list, and its back
// (or the invites sent) shows the list again; the list's back closes the picker. The desktop keeps its panel.
class PeoplePickerPagesTest : public ::testing::Test {
protected:
  PeoplePickerPagesTest() {
    MessagingContactsPorts contacts;
    contacts.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      view.messaging_ready = true;
      return view;
    };
    picker.BindContactsPorts(contacts);
    MessagingPeoplePickerPorts ports;
    ports.get_thread = [](const std::string& thread_id) -> Roe<std::optional<Thread>> {
      Thread thread;
      thread.id = thread_id;
      thread.kind = ThreadKind::Group;
      thread.group_id = "g1";
      return std::optional<Thread>(thread);
    };
    ports.list_group_roster = [](const std::string&) -> Roe<std::vector<GroupRosterMember>> {
      return std::vector<GroupRosterMember>{{.member_identity = "acct:ann"}, {.member_identity = "acct:bo"}};
    };
    picker.BindPickerPorts(ports);
    ShellNavigationPorts navigation;
    navigation.snapshot = []() { return ShellChromeSnapshot{}; };
    navigation.push_layer = [this](const PaneSpec& spec) {
      layers.push_back(spec.key);
      return static_cast<int>(layers.size());
    };
    navigation.close_layer = [](int) {};
    navigation.push_page = [this](const PaneSpec& spec) {
      pages.emplace_back(next_page, spec.key);
      return next_page++;
    };
    navigation.has_transient = [this](const int id) {
      return std::any_of(pages.begin(), pages.end(), [id](const auto& page) { return page.first == id; });
    };
    navigation.close_transient = [this](const int id) {
      while (navigation_has(id)) {
        Pop();
      }
    };
    picker.BindShellNavigation(navigation);
  }

  bool navigation_has(const int id) const {
    return std::any_of(pages.begin(), pages.end(), [id](const auto& page) { return page.first == id; });
  }

  /** The shell pops the top page and tells its owner (Application's hook). */
  void Pop() {
    const auto [id, key] = pages.back();
    pages.pop_back();
    if (key != "people_picker" && key != PeoplePickerController::kNamePageKey) {
      return;
    }
    picker.OnPagePopped(id); // Application's hook, for both keys
    // The shell names the top-most picker page left (ShellHost::NotifyPagesShown).
    for (auto it = pages.rbegin(); it != pages.rend(); ++it) {
      if (it->second == key) {
        picker.OnPageShown(it->first);
        break;
      }
    }
  }

  std::vector<std::string> Keys() const {
    std::vector<std::string> keys;
    for (const auto& page : pages) {
      keys.push_back(page.second);
    }
    return keys;
  }

  PeoplePickerController picker;
  std::vector<std::pair<int, std::string>> pages;
  std::vector<std::string> layers;
  int next_page = 1;
};

TEST_F(PeoplePickerPagesTest, TheMemberListIsAPagePushedOverWhereTheUserIs) {
  pages.emplace_back(next_page++, "group_info");
  picker.OpenForGroupMembers("t1");
  EXPECT_EQ(Keys(), (std::vector<std::string>{"group_info", "people_picker"}));
  EXPECT_TRUE(layers.empty()) << "a page, not a sheet over the group's info";
  EXPECT_EQ(Access::Title(picker), ViewText("people_picker.title_group_members"));
  EXPECT_EQ(Access::Rows(picker).size(), 2u);

  Pop(); // its back
  EXPECT_EQ(Keys(), (std::vector<std::string>{"group_info"}));
  EXPECT_TRUE(Access::Rows(picker).empty()) << "closed with its page";
}

TEST_F(PeoplePickerPagesTest, AddMembersIsPushedOverTheListAndItsBackShowsTheListAgain) {
  picker.OpenForGroupMembers("t1");
  Access::AddMembers(picker);
  EXPECT_EQ(Keys(), (std::vector<std::string>{"people_picker", "people_picker"}));
  EXPECT_EQ(Access::Title(picker), ViewText("people_picker.add_members"));

  Pop(); // Add members' back
  EXPECT_EQ(Keys(), (std::vector<std::string>{"people_picker"}));
  EXPECT_EQ(Access::Title(picker), ViewText("people_picker.title_group_members"))
      << "the list under it shows its group";
  EXPECT_EQ(Access::Rows(picker).size(), 2u);
}

TEST_F(PeoplePickerPagesTest, CancellingAddMembersPopsOnlyItsPage) {
  picker.OpenForGroupMembers("t1");
  Access::AddMembers(picker);
  Access::Cancel(picker);
  EXPECT_EQ(Keys(), (std::vector<std::string>{"people_picker"}));
  EXPECT_EQ(Access::Title(picker), ViewText("people_picker.title_group_members"));
}

// A re-invite (or a role, or a removal) in a group reads the member list again only when the list shows that group.
TEST_F(PeoplePickerPagesTest, AChangeInItsGroupReadsTheListAgainAndAnotherGroupsDoesNot) {
  std::vector<GroupRosterMember> roster{{.member_identity = "acct:ann"}, {.member_identity = "acct:bo"}};
  MessagingPeoplePickerPorts ports;
  ports.get_thread = [](const std::string& thread_id) -> Roe<std::optional<Thread>> {
    Thread thread;
    thread.id = thread_id;
    thread.kind = ThreadKind::Group;
    thread.group_id = "g1";
    return std::optional<Thread>(thread);
  };
  ports.list_group_roster = [&roster](const std::string&) -> Roe<std::vector<GroupRosterMember>> { return roster; };
  picker.BindPickerPorts(ports);
  picker.OpenForGroupMembers("t1");
  ASSERT_EQ(Access::Rows(picker).size(), 2u);
  roster.push_back({.member_identity = "acct:cy"});
  Access::GroupChanged(picker, "g2");
  EXPECT_EQ(Access::Rows(picker).size(), 2u) << "another group's change";
  Access::GroupChanged(picker, "g1");
  EXPECT_EQ(Access::Rows(picker).size(), 3u) << "its own group's: read again";
}

TEST_F(PeoplePickerPagesTest, AddMembersFromTheGroupsInfoIsAPageOverItThatClosesThePicker) {
  pages.emplace_back(next_page++, "group_info");
  picker.OpenForGroupAddMembers("t1");
  EXPECT_EQ(Keys(), (std::vector<std::string>{"group_info", "people_picker"}));
  Access::Cancel(picker);
  EXPECT_EQ(Keys(), (std::vector<std::string>{"group_info"}));
  EXPECT_TRUE(Access::Rows(picker).empty());
}

TEST_F(PeoplePickerPagesTest, OpeningAnotherPickerClosesTheListsPages) {
  pages.emplace_back(next_page++, "group_info");
  picker.OpenForGroupMembers("t1");
  Access::AddMembers(picker);
  picker.OpenFree(); // a new group elsewhere: the group's pages go, its own pick is pushed
  EXPECT_EQ(Keys(), (std::vector<std::string>{"group_info", "people_picker"}));
  EXPECT_TRUE(layers.empty());
}

// A new group (Hongwei 2026-12-24): its pick is a page pushed over where the user is (New chat here), and Next pushes
// the page naming the group over it, the same in every layout; the name's back shows the pick with its ticks; Create
// makes the group and opens its chat, the picker's pages gone and New chat and Add contact with them (wherever they
// were: the chat opens on Chats, and they would wait on their own tab's stack).
TEST_F(PeoplePickerPagesTest, ANewGroupIsAPickThenItsNamePushedOverWhereTheUserIs) {
  std::vector<Contact> people;
  for (const char* name : {"Ann", "Bo", "Cy"}) {
    Contact contact;
    contact.id = std::string("c-") + name;
    contact.display_name = name;
    contact.ids.push_back(mesh::ContactId{mesh::ContactIdKind::Account, std::string("acct-") + name, true});
    people.push_back(contact);
  }
  MessagingContactsPorts contacts;
  contacts.snapshot = []() {
    MessagingView view;
    view.initialized = true;
    view.messaging_ready = true;
    return view;
  };
  contacts.list_contacts = [people]() { return Roe<std::vector<Contact>>(people); };
  picker.BindContactsPorts(contacts);
  MessagingPeoplePickerPorts ports;
  std::vector<std::string> made;
  ports.create_group = [&made](const std::string& title, const std::vector<std::string>& ids) {
    made.push_back(title + ":" + std::to_string(ids.size()));
    Thread thread;
    thread.id = "t-new";
    thread.kind = ThreadKind::Group;
    return Roe<Thread>(thread);
  };
  picker.BindPickerPorts(ports);
  UnlockEnsurePorts unlock;
  unlock.ensure_unlocked = [](std::function<void(bool)> done) { done(true); };
  picker.BindUnlockEnsure(unlock);
  ChatSessionPorts chat;
  std::vector<std::string> opened;
  chat.select_thread = [&opened](const std::string& id) { opened.push_back(id); };
  picker.BindChatPorts(chat);
  ContactsNotifyPorts notify;
  notify.close_start_pages = [this]() { // ContactsController: New chat and Add contact, on whichever stack they are
    std::erase_if(pages, [](const auto& page) { return page.second == "new_chat" || page.second == "add_contact"; });
  };
  picker.BindContactsNotify(notify);

  pages.emplace_back(next_page++, "add_contact");
  pages.emplace_back(next_page++, "new_chat");
  picker.OpenFree();
  EXPECT_EQ(Keys(), (std::vector<std::string>{"add_contact", "new_chat", "people_picker"}));
  EXPECT_TRUE(layers.empty()) << "a page, not a sheet";
  const int pick = pages.back().first;
  EXPECT_EQ(picker.PageTitle(pick), Access::Title(picker));
  Access::Tap(picker, "c-Ann");
  Access::Tap(picker, "c-Bo");
  ASSERT_TRUE(Access::ConfirmEnabled(picker));
  Access::Confirm(picker); // Next
  Access::Confirm(picker); // a second tap while the name page slides in
  EXPECT_EQ(Keys(), (std::vector<std::string>{"add_contact", "new_chat", "people_picker",
                                              PeoplePickerController::kNamePageKey}))
      << "one name page";
  EXPECT_EQ(picker.PageTitle(pages.back().first), ViewText("people_picker.group_title_prompt"));
  EXPECT_EQ(picker.PageTitle(pick), Access::Title(picker)) << "the pick keeps its title under it";
  EXPECT_EQ(Access::MembersNamed(picker), 2u);
  EXPECT_FALSE(Access::GroupTitle(picker).empty()) << "a name made from the people picked";

  Pop(); // the name's back
  EXPECT_EQ(Keys(), (std::vector<std::string>{"add_contact", "new_chat", "people_picker"}));
  EXPECT_EQ(Access::MembersNamed(picker), 0u);
  EXPECT_TRUE(Access::ConfirmEnabled(picker)) << "the ticks kept";

  Access::Confirm(picker);
  Access::Create(picker);
  EXPECT_EQ(made.size(), 1u);
  EXPECT_EQ(opened, std::vector<std::string>{"t-new"}) << "the group's chat opens by its route";
  EXPECT_TRUE(Keys().empty()) << "the picker's pages go, and New chat and Add contact under them";
}

// From a direct chat ("Add people…") and from a call ("Make a group…"), a new group's pick is a page too.
TEST_F(PeoplePickerPagesTest, ANewGroupFromAChatOrACallIsAPageToo) {
  MessagingPeoplePickerPorts ports;
  ports.create_group_from_call = [](const std::string&, const std::string&, const std::vector<std::string>&) {
    return Roe<Thread>::error(Error("not in this test"));
  };
  picker.BindPickerPorts(ports);
  int call_shrunk = 0;
  CallActionsPorts call;
  call.minimize_chrome = [&call_shrunk]() { ++call_shrunk; };
  picker.BindCallActions(call);
  pages.emplace_back(next_page++, "chat");
  picker.OpenFromDm("c-ann");
  EXPECT_EQ(Keys(), (std::vector<std::string>{"chat", "people_picker"}));
  EXPECT_EQ(call_shrunk, 0) << "no call to move aside";
  picker.OpenForCallMakeGroup("call-1");
  EXPECT_EQ(Keys(), (std::vector<std::string>{"chat", "people_picker"})) << "one pick at a time";
  EXPECT_TRUE(layers.empty());
  // The call's screen is over the pages: it goes to its chip, so the pick is seen, and the chip brings the call back.
  EXPECT_EQ(call_shrunk, 1);
}

TEST_F(PeoplePickerPagesTest, TheMemberListIsAPageInEveryLayout) {
  // The picker asks for no layout (adaptive-layout AL006): the shell shows the page on the stack or in the column.
  picker.OpenForGroupMembers("t1");
  EXPECT_EQ(Keys(), (std::vector<std::string>{"people_picker"}));
  EXPECT_TRUE(layers.empty());
}

} // namespace
} // namespace pp::dude::present
