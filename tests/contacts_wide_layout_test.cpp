// The Contacts page in the wide layout (design step 3, page A): contacts.rml in a split's list column and
// contact_detail.rml (the selected contact) in its detail column over the controller's real data model and the real stylesheets, at the
// widths the window gives them at 768 / 900 / 1280. The rows are the phone's (44dp avatar, bold name, star), the page is the
// phone's contact page in a centred column, and nothing is clipped.
#include "common/runtime/AppRuntime.h"
#include "i18n/LocalizationService.h"
#include "present/contacts/ContactsController.h"
#include "view/shell/DataModelHost.h"
#include "view/ContextMenuHost.h"
#include "view/ViewCatalog.h"
#include "core/directory/DirectoryWords.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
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

GroupListEntry GroupEntry(const std::string& thread_id, const std::string& title, const size_t members) {
  GroupListEntry entry;
  entry.thread_id = thread_id;
  entry.title = title;
  entry.stable_id = "group:" + thread_id;
  entry.member_count = members;
  return entry;
}

std::string ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

std::string Asset(const char* relative) {
  return ReadAll(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
}

/** A view as the shell mounts it: includes and words expanded (ViewCatalog::LoadBody). */
std::string View(const char* key) {
  return ViewCatalog::LoadBody(key);
}

constexpr const char* kContext = "contacts-wide-layout-test";
constexpr int kRail = 64;
constexpr int kList = 320;

class ContactsWideLayoutTest : public ::testing::Test {
protected:
  void SetUp() override {
    ContactsController::InstallInstance(controller_);
    AppRuntime::Initialize(AppRuntimeConfig{});
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetRenderInterface(&render_);
    ui::SetSystemInterface(&system_);
    ASSERT_TRUE(ui::Initialise());
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/LatoLatin-Regular.ttf"));
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", true));
    context_ = ui::CreateContext(kContext, {1280, 800});
    ASSERT_NE(context_, nullptr);

    ShellNavigationPorts nav;
    nav.snapshot = [this]() {
      ShellChromeSnapshot chrome;
      chrome.column_layout = ColumnLayout::Split;
      chrome.nav_tab = NavTab::Contacts;
      chrome.contacts_tab = true;
      chrome.primary_pane_key = primary_;
      return chrome;
    };
    nav.show_page = [this](const PaneSpec& spec) { // wide: the pick beside the list (ShellHost::ShowPage)
      primary_ = spec.key;
      return 100 + static_cast<int>(++shown_);
    };
    nav.open_contacts = []() { return 0; }; // the tab
    nav.push_transient = [this](const PaneSpec& spec) {
      pushed_.push_back(spec.key);
      return static_cast<int>(pushed_.size());
    };
    nav.push_page = nav.push_transient;
    nav.pop_transient = [this]() {
      if (!pushed_.empty()) {
        pushed_.pop_back();
      }
    };
    controller_.BindShellNavigation(nav);

    MessagingContactsPorts ports;
    ports.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      return view;
    };
    store_ = {MakeContact("c-ann", "Ann Lee"),
              MakeContact("c-alexander", "Alexander Maximilian von Hohenzollern-Sigmaringen III")};
    ports.list_contacts = [this]() -> Roe<std::vector<Contact>> { return store_; };
    ports.get_contact = [this](const std::string& id) -> Roe<std::optional<Contact>> {
      for (const Contact& contact : store_) {
        if (contact.id == id) {
          return std::optional<Contact>{contact};
        }
      }
      return std::optional<Contact>{};
    };
    ports.list_groups = [this]() -> Roe<std::vector<GroupListEntry>> { return groups_; };
    controller_.BindContactsPorts(ports);
    controller_.OnNavTabActivated();
    ASSERT_TRUE(controller_.RegisterModel(context_));
  }
  void TearDown() override {
    controller_.BindContactsPorts({});
    controller_.BindShellNavigation({});
    DataModelHost::Instance().Clear();
    ui::RemoveContext(kContext);
    ui::Shutdown();
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
    AppRuntime::Shutdown();
    ContactsController::ClearInstance();
  }

  static Contact MakeContact(const std::string& id, const std::string& name) {
    Contact contact;
    contact.id = id;
    contact.display_name = name;
    contact.remote.nickname = name;
    contact.remote.ids = {{pp::core::ContactIdKind::Account, "account:" + id, true}};
    SyncContactMirrors(contact);
    return contact;
  }

  /** The list column and the detail column side by side in a wide-root window `window_dp` wide. */
  void Load(const int window_dp) {
    const int list = std::max(280, std::min(kList, window_dp - kRail - 420));
    const int detail = window_dp - kRail - list;
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
        "<div class=\"shell-body shell-body--rail\" style=\"position: absolute; top: 0; left: 0; width: " +
        std::to_string(window_dp) +
        "dp; height: 700dp;\"><div id=\"shell-columns\" class=\"shell-columns column--wide input--pointer\">"
        "<div class=\"shell-layer "
        "shell-layer-base\">"
        "<div id=\"list\" class=\"shell-pane shell-pane-secondary column--list\" style=\"position: absolute; left: " +
        std::to_string(kRail) + "dp; width: " + std::to_string(list) +
        "dp; height: 700dp;\"><div class=\"shell-pane-body\">" + View("contacts") +
        "</div></div><div id=\"detail\" class=\"shell-pane shell-pane-primary\" style=\"position: absolute; left: " +
        std::to_string(kRail + list) + "dp; width: " + std::to_string(detail) +
        "dp; height: 700dp;\"><div class=\"shell-pane-body\">" + View("contact_detail") +
        "</div></div></div></div></div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    context_->Update();
  }
  /** A view as a stacked page `window_dp` wide (a phone's pushed page: the compact layer in a narrow column). */
  void LoadStacked(const char* key, const int window_dp) {
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
        "<div class=\"shell-body shell-body--capsule\" style=\"position: absolute; top: 0; left: 0; width: " +
        std::to_string(window_dp) +
        "dp; height: 700dp;\"><div id=\"shell-columns\" class=\"shell-columns column--narrow input--touch\">"
        "<div class=\"shell-layer shell-layer-transient shell-layer-compact\" style=\"position: absolute; left: 0; "
        "width: " +
        std::to_string(window_dp) + "dp; height: 700dp;\"><div class=\"shell-pane-body\">" + View(key) +
        "</div></div></div></div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    context_->Update();
  }
  /** One view alone in a wide-root window `window_dp` wide (a pushed page: the transient layer is the whole window). */
  void LoadPage(const char* key, const int window_dp) {
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
        "<div class=\"shell-body shell-body--rail\" style=\"position: absolute; top: 0; left: 0; width: " +
        std::to_string(window_dp) +
        "dp; height: 700dp;\"><div id=\"shell-columns\" class=\"shell-columns column--wide input--pointer\">"
        "<div id=\"page\" class=\"shell-pane shell-pane-transient\" style=\"position: absolute; left: 0; width: " +
        std::to_string(window_dp) + "dp; height: 700dp;\"><div class=\"shell-pane-body\">" + View(key) +
        "</div></div></div></div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    context_->Update();
  }
  struct Box {
    float left, top, right, bottom;
    float W() const { return right - left; }
    float H() const { return bottom - top; }
  };
  static Box BoxOf(ui::Element* element) {
    const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Border);
    const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Border);
    return {at.x, at.y, at.x + size.x, at.y + size.y};
  }
  /** The elements drawn: data-for leaves a hidden template after its rows and data-if only hides, so zero-size ones
   *  (display: none) are left out. */
  ui::ElementList All(const char* selector) {
    ui::ElementList found;
    document_->QuerySelectorAll(found, selector);
    ui::ElementList drawn;
    for (ui::Element* element : found) {
      if (BoxOf(element).H() > 0.f) {
        drawn.push_back(element);
      }
    }
    return drawn;
  }
  ui::Element* One(const char* selector) {
    const ui::ElementList found = All(selector);
    return found.empty() ? nullptr : found[0];
  }
  void Pick(const size_t row) {
    const ui::ElementList rows = All(".contacts-row");
    ASSERT_LT(row, rows.size());
    rows[row]->DispatchEvent(ui::EventId::Click, {});
    context_->Update();
    context_->Update();
  }

  NullRender render_;
  QuietSystem system_;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  ContactsController controller_;
  std::vector<Contact> store_;
  std::vector<GroupListEntry> groups_;
  std::vector<std::string> pushed_;
  std::string primary_;
  size_t shown_ = 0;
};

TEST_F(ContactsWideLayoutTest, TheListIsThePhonesRowsInsideTheColumnAtEveryWidth) {
  for (const int window : {768, 900, 1280}) {
    SCOPED_TRACE(window);
    Load(window);
    const Box column = BoxOf(One("#list"));
    ui::ElementList rows = All(".contacts-row");
    ASSERT_EQ(rows.size(), 2u);
    for (ui::Element* row : rows) {
      const Box box = BoxOf(row);
      EXPECT_GE(box.H(), 44.f) << "a click target of at least 44dp";
      EXPECT_GE(box.left, column.left);
      EXPECT_LE(box.right, column.right) << "no row spills out of the column";
    }
    // The phone's row: a 44dp avatar, then the name; no badge, no account line.
    ui::Element* avatar = One(".contacts-row-avatar-frame");
    ASSERT_NE(avatar, nullptr);
    EXPECT_FLOAT_EQ(BoxOf(avatar).W(), 44.f);
    EXPECT_FLOAT_EQ(BoxOf(avatar).H(), 44.f);
    EXPECT_EQ(All(".contacts-row-subtitle--desktop").size(), 0u) << "the phone row shows the name only";
    EXPECT_EQ(All(".contacts-trust-badge").size(), 0u);
    // The plus is at the header's right end, the search field under the title.
    ui::Element* plus = One(".sidebar-new-chat");
    ASSERT_NE(plus, nullptr);
    EXPECT_LE(BoxOf(plus).right, column.right);
    EXPECT_GT(BoxOf(One(".chat-search")).top, BoxOf(One(".sidebar-header")).top);
  }
}

TEST_F(ContactsWideLayoutTest, TheSelectedContactIsThePhonesPageInACentredColumn) {
  for (const int window : {768, 900, 1280}) {
    SCOPED_TRACE(window);
    Load(window);
    Pick(0);
    EXPECT_EQ(primary_, "contact_detail");
    const Box pane = BoxOf(One("#detail"));
    ui::Element* panel = One(".contact-detail-panel");
    ASSERT_NE(panel, nullptr);
    EXPECT_LE(BoxOf(panel).W(), 640.f) << "a column, not the whole window";
    EXPECT_GE(BoxOf(panel).left, pane.left);
    EXPECT_LE(BoxOf(panel).right, pane.right);
    // The phone's page: a 96dp avatar, cards, and the Block / Remove card; the older desktop blocks are gone.
    EXPECT_FLOAT_EQ(BoxOf(One(".contact-detail-avatar-frame")).W(), 96.f);
    EXPECT_GE(All(".cd-card").size(), 3u);
    EXPECT_EQ(All(".contacts-detail-body").size(), 0u);
    EXPECT_EQ(All(".contacts-actions").size(), 0u);
    for (ui::Element* card : All(".cd-card")) {
      EXPECT_LE(BoxOf(card).right, BoxOf(panel).right);
    }
    for (ui::Element* row : All(".cd-row")) {
      EXPECT_GE(BoxOf(row).H(), 44.f);
    }
  }
}

// One page for both: a split column scrolls the full-width scroller around the 640dp page, a stacked page the page
// itself (contact_detail.rml); the older desktop blocks (the edit field, the directory lines, Message) are gone.
TEST_F(ContactsWideLayoutTest, TheContactPageIsOneViewInItsScroller) {
  const std::string page = View("contact_detail");
  EXPECT_EQ(page.find("contacts-detail-body"), std::string::npos);
  EXPECT_EQ(page.find("contacts-actions"), std::string::npos);
  Load(1280);
  Pick(0);
  ui::Element* scroller = One(".contact-detail-scroll");
  ASSERT_NE(scroller, nullptr);
  EXPECT_NEAR(BoxOf(scroller).W(), BoxOf(One("#detail")).W(), 0.5f) << "the scroller is the pane's width";
  EXPECT_EQ(scroller->GetComputedValues().overflow_y(), ui::Style::Overflow::Auto);
  EXPECT_EQ(One(".contact-detail-panel")->GetParentNode(), scroller);
  document_->Close();
  context_->Update();
  LoadStacked("contact_detail", 390);
  ui::Element* stacked = One(".contact-detail-panel");
  ASSERT_NE(stacked, nullptr);
  EXPECT_EQ(stacked->GetComputedValues().overflow_y(), ui::Style::Overflow::Scroll)
      << "a stacked page scrolls itself, and springs back even when it fits (a pushed page's nav-bar-scroll)";
  EXPECT_NEAR(BoxOf(stacked).H(), BoxOf(One(".contact-detail-scroll")).H(), 0.5f);
  EXPECT_NEAR(BoxOf(stacked).H(), 700.f, 0.5f) << "the whole page's height";
}

// What a left swipe does on a phone contact row (Info, Voice, Video, More) is reachable here without a swipe: the row's
// hover buttons (hidden until the pointer is over the row, 44dp when shown) and a right-click menu with the same four.
TEST_F(ContactsWideLayoutTest, TheSwipeActionsAreHoverButtonsAndARightClickMenu) {
  Load(768);
  EXPECT_EQ(All(".contacts-row-action").size(), 0u) << "not drawn until the pointer is over a row";
  ui::ElementList all_rows;
  document_->QuerySelectorAll(all_rows, ".contacts-row-actions");
  ASSERT_GE(all_rows.size(), 2u);
  all_rows[0]->SetProperty("display", "flex"); // what :hover does
  context_->Update();
  context_->Update();
  const ui::ElementList buttons = All(".contacts-row-action");
  ASSERT_EQ(buttons.size(), 3u) << "Voice, Video, More";
  const Box column = BoxOf(One("#list"));
  for (ui::Element* button : buttons) {
    EXPECT_GE(BoxOf(button).W(), 44.f);
    EXPECT_GE(BoxOf(button).H(), 44.f);
    EXPECT_LE(BoxOf(button).right, column.right);
  }
  // The row still shows its name beside them.
  EXPECT_GT(BoxOf(One(".contacts-row-title")).W(), 0.f);

  std::vector<std::string> ids;
  for (const ContextMenuAction& action : controller_.ContactRowMenuActions("c-ann")) {
    ids.push_back(action.id);
  }
  EXPECT_EQ(ids, (std::vector<std::string>{"contact_info", "contact_voice", "contact_video", "block", "remove"}));
  EXPECT_TRUE(controller_.ContactRowMenuActions("").empty());
}

// The row menu is the pointer's (adaptive-layout DESIGN § 5): the controller offers it in every layout, the view opens it
// on a right click and never on a touch's long press, which keeps doing nothing on a contact row.
TEST_F(ContactsWideLayoutTest, ARightClickOnARowOpensItsMenuAndATouchsLongPressDoesNot) {
  Load(768);
  ContextMenuHost::Instance().Install(context_);
  ui::Element* row = nullptr;
  for (ui::Element* candidate : All(".contacts-row")) {
    if (candidate->HasAttribute("contact-id")) {
      row = candidate;
      break;
    }
  }
  ASSERT_NE(row, nullptr);
  for (const bool touch : {false, true}) {
    ContextMenuHost::Instance().ShowAt({.position = {100, 100}, .target = row, .context = context_, .touch = touch});
    EXPECT_EQ(ContextMenuHost::Instance().IsOpen(), !touch) << (touch ? "a long press" : "a right click");
    ContextMenuHost::Instance().Dismiss();
  }
}

// A linked or restored account whose contacts have not come over yet: the list column shows the phone's spinner and line
// in place of the empty state (AccountSyncState), then "Still syncing" once it is late, and the empty state again after.
TEST_F(ContactsWideLayoutTest, AnAccountStillSyncingShowsTheSpinnerAndLineInsteadOfTheEmptyState) {
  store_.clear();
  controller_.Refresh();
  controller_.SetAccountSync(/*syncing=*/true, /*delayed=*/false);
  for (const int window : {768, 1280}) {
    SCOPED_TRACE(window);
    Load(window);
    const Box column = BoxOf(One("#list"));
    ui::Element* pending = One(".contacts-panel .sync-pending");
    ASSERT_NE(pending, nullptr) << "the indicator is drawn in the wide list column";
    EXPECT_GE(BoxOf(pending).left, column.left);
    EXPECT_LE(BoxOf(pending).right, column.right);
    ui::Element* spinner = One(".sync-pending-spinner");
    ASSERT_NE(spinner, nullptr);
    EXPECT_FLOAT_EQ(BoxOf(spinner).W(), 34.f) << "28dp inside a 3dp ring, as on the phone";
    EXPECT_FLOAT_EQ(BoxOf(spinner).H(), 34.f);
    const ui::ElementList lines = All(".sync-pending p");
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0]->GetInnerRML(), Tr("account_sync.pending"));
    EXPECT_GT(BoxOf(lines[0]).top, BoxOf(spinner).bottom - 0.5f) << "the line under the spinner";
    EXPECT_EQ(All(".contacts-empty").size(), 0u) << "no \"add someone\" while the contacts are still coming";
    document_->Close();
    context_->Update();
  }
  controller_.SetAccountSync(/*syncing=*/false, /*delayed=*/true);
  Load(900);
  EXPECT_EQ(All(".sync-pending-spinner").size(), 0u);
  const ui::ElementList late = All(".sync-pending p");
  ASSERT_EQ(late.size(), 1u);
  EXPECT_EQ(late[0]->GetInnerRML(), Tr("account_sync.delayed"));
  document_->Close();
  context_->Update();
  controller_.SetAccountSync(false, false);
  Load(900);
  EXPECT_EQ(All(".sync-pending").size(), 0u);
  EXPECT_EQ(All(".contacts-empty").size(), 1u) << "the empty state is back once the sync is over";
}

TEST_F(ContactsWideLayoutTest, ALongNameDoesNotPushTheRowOrThePageOutOfTheirColumns) {
  Load(768);
  Pick(0); // sorted: "Alexander Maximilian von Hohenzollern-Sigmaringen III" first
  const Box column = BoxOf(One("#list"));
  for (ui::Element* title : All(".contacts-row-title")) {
    EXPECT_LE(BoxOf(title).right, column.right);
  }
  EXPECT_LE(BoxOf(One(".contact-detail-title-block")).right, BoxOf(One("#detail")).right);
}

// The Groups card (phone: a row on Contacts and on New chat; here the list column holds both pages' entries): a card of
// its own under New group / Add contact, the count on its right, a click pushes the Groups list. Hidden while searching.
TEST_F(ContactsWideLayoutTest, TheGroupsCardIsUnderTheTwoTilesWithItsCountAndOpensTheList) {
  groups_ = {GroupEntry("t1", "Book club", 3), GroupEntry("t2", "Walkers", 5)};
  controller_.Refresh();
  for (const int window : {768, 1280}) {
    SCOPED_TRACE(window);
    Load(window);
    const Box column = BoxOf(One("#list"));
    ui::Element* card = One(".nc-actions--groups .nc-action");
    ASSERT_NE(card, nullptr);
    EXPECT_GE(BoxOf(card).H(), 44.f);
    EXPECT_GE(BoxOf(card).left, column.left);
    EXPECT_LE(BoxOf(card).right, column.right);
    const ui::ElementList tiles = All(".nc-actions .nc-action");
    ASSERT_EQ(tiles.size(), 3u);
    EXPECT_GE(BoxOf(card).top, BoxOf(tiles[0]).bottom - 0.5f) << "under New group / Add contact";
    EXPECT_EQ(One(".nc-actions--groups .nc-action-label")->GetInnerRML(), Tr("groups.title"));
    EXPECT_EQ(One(".nc-actions--groups .nc-action-count")->GetInnerRML(), "2");
    EXPECT_LE(BoxOf(One(".nc-actions--groups .nc-action-count")).right, BoxOf(card).right);
    document_->Close();
    context_->Update();
  }
  Load(900);
  pushed_.clear();
  One(".nc-actions--groups .nc-action")->DispatchEvent(ui::EventId::Click, {});
  EXPECT_EQ(pushed_, (std::vector<std::string>{"group_list"}));
  controller_.OnGroupListDismissed(1);
}

// One view: a stacked page shows the Groups row in the list, a split's list column the card above it (only-narrow /
// only-wide); the header and the search above the scroll are the split's, the search in the scroll the stacked page's.
TEST_F(ContactsWideLayoutTest, OneViewShowsTheGroupsRowStackedAndTheCardInASplit) {
  Load(900);
  EXPECT_EQ(All(".contacts-groups-row").size(), 0u);
  EXPECT_EQ(All(".nc-actions--groups").size(), 1u);
  EXPECT_EQ(All(".contacts-wide-header").size(), 1u);
  EXPECT_EQ(All(".contacts-wide-search").size(), 1u);
  EXPECT_EQ(All(".contacts-phone-search").size(), 0u);
  document_->Close();
  context_->Update();
  LoadStacked("contacts", 390);
  EXPECT_EQ(All(".contacts-groups-row").size(), 1u);
  EXPECT_EQ(All(".nc-actions").size(), 0u) << "no New chat tiles and no Groups card";
  EXPECT_EQ(All(".contacts-wide-header").size(), 0u) << "the stack bar has the title and the plus";
  EXPECT_EQ(All(".contacts-wide-search").size(), 0u);
  EXPECT_EQ(All(".contacts-phone-search").size(), 1u);
  EXPECT_EQ(All(".contacts-row-action").size(), 0u);
  EXPECT_NE(ViewCatalog::LoadBody("group_list").find("page-large-title"), std::string::npos) << "phone page as it was";
}

// The Groups list on the wide window: the phone's card of rows in a column of 640dp at most, the large title above; each
// row 60dp and carrying `session-id` (a right click gives the Chats list's menu for the group); empty line when none.
TEST_F(ContactsWideLayoutTest, TheWideGroupListIsACentredColumnOfRowsWithTheirSessionIds) {
  groups_ = {GroupEntry("t1", "Book club", 3), GroupEntry("t2", "Walkers", 5)};
  controller_.Refresh();
  controller_.OpenGroupList();
  for (const int window : {768, 1280}) {
    SCOPED_TRACE(window);
    LoadPage("group_list", window);
    const Box page = BoxOf(One("#page"));
    ui::Element* column = One(".group-list-column");
    ASSERT_NE(column, nullptr);
    EXPECT_LE(BoxOf(column).W(), 640.f);
    EXPECT_GE(BoxOf(column).left, page.left);
    EXPECT_LE(BoxOf(column).right, page.right);
    ASSERT_EQ(All(".page-large-title").size(), 1u) << "its own large title, the stack bar's on a phone";
    EXPECT_NEAR(BoxOf(All(".page-large-title")[0]).left, BoxOf(column).left + 16.f, 1.f);
    EXPECT_NEAR(BoxOf(All(".page-large-title")[0]).H(), 34.f, 1.f);
    const ui::ElementList rows = All(".group-list-row");
    ASSERT_EQ(rows.size(), 2u);
    for (ui::Element* row : rows) {
      EXPECT_GE(BoxOf(row).H(), 44.f);
      EXPECT_LE(BoxOf(row).right, BoxOf(column).right);
      EXPECT_FALSE(row->GetAttribute("session-id", ui::String()).empty());
    }
    EXPECT_EQ(std::string(rows[0]->GetAttribute("session-id", ui::String()).c_str()), "t1");
    EXPECT_EQ(All(".blocked-empty").size(), 0u);
    document_->Close();
    context_->Update();
  }
  controller_.OnGroupListDismissed(1);
  groups_.clear();
  controller_.Refresh();
  controller_.OpenGroupList();
  LoadPage("group_list", 900);
  EXPECT_EQ(All(".group-list-row").size(), 0u);
  ASSERT_EQ(All(".blocked-empty").size(), 1u);
  EXPECT_EQ(All(".blocked-empty")[0]->GetInnerRML(), Tr("groups.empty"));
  controller_.OnGroupListDismissed(1);
}

// Feedback: on the desktop Contacts list a click on a letter of the A-Z index did not take the list to that letter.
// The real controller and the real wide page; the press goes through the context's mouse events.
TEST_F(ContactsWideLayoutTest, AClickOnALetterOfTheIndexScrollsTheListToItsSection) {
  store_.clear();
  for (char c = 'A'; c <= 'Z'; ++c) {
    for (int i = 0; i < 3; ++i) {
      store_.push_back(
          MakeContact(std::string("c-") + c + std::to_string(i), std::string(1, c) + "name" + std::to_string(i)));
    }
  }
  controller_.Refresh();
  Load(1280);
  ui::Element* scroller = One(".contacts-list-view");
  ASSERT_NE(scroller, nullptr);
  ui::ElementList all_rows = All(".contacts-row");
  ASSERT_GT(all_rows.size(), 10u);
  const Box last = BoxOf(all_rows.back());
  ASSERT_GT(last.bottom, BoxOf(scroller).bottom) << "the rows have to run past the list's bottom edge";
  ASSERT_FLOAT_EQ(scroller->Scroll().GetScrollTop(), 0.f);
  const ui::ElementList letters = All(".contacts-index-letter");
  ASSERT_GE(letters.size(), 26u); // A-Z and #
  const Box m = BoxOf(letters[12]);
  const int x = static_cast<int>((m.left + m.right) / 2.f);
  const int y = static_cast<int>((m.top + m.bottom) / 2.f);
  context_->ProcessMouseMove(x, y, 0);
  context_->Update();
  context_->ProcessMouseButtonDown(0, 0);
  context_->Update();
  context_->ProcessMouseButtonUp(0, 0);
  context_->Update();
  context_->Update();
  const ui::ElementList headers = All(".contacts-section-header");
  ASSERT_EQ(headers.size(), 26u);
  EXPECT_NEAR(BoxOf(headers[12]).top, BoxOf(scroller).top, 2.f) << "the M section is at the top of the list";
}

} // namespace
} // namespace pbr
