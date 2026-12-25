// A new group as pushed pages (Hongwei 2026-12-24): the pick, then the page naming the group, pushed over where the user
// is, the same flow on a phone and in a tablet's split. With the real views, stylesheets and shell markup
// (ShellLayoutRml) and the picker's own model: the people are listed in full on the pick, its Cancel and Next are drawn
// on the page, Next pushes the name page (its field, who is in it, Create), and Create makes the group. Driven by taps
// on the drawn elements.
#include "i18n/LocalizationService.h"
#include "present/contacts/PeoplePickerController.h"
#include "core/directory/DirectoryWords.h"
#include "view/shell/DataModelHost.h"
#include "view/ShellLayout.h"
#include "view/shell/ShellLayoutRml.h"
#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>
#include <algorithm>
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
  ui::TextureHandle LoadTexture(ui::Vector2i& dimensions, const ui::String&) override {
    dimensions = {24, 24};
    return 2;
  }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

class TestClock : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return now; }
  double now = 0.0;
};

std::string Asset(const std::string& relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

/** A view as the catalog gives it: its `{{include:key}}` parts in place (ViewCatalog::LoadBody). */
std::string View(const std::string& key) {
  std::string body = Asset("views/" + key + ".rml");
  const std::string prefix = "{{include:";
  for (size_t at = body.find(prefix); at != std::string::npos; at = body.find(prefix, at)) {
    const size_t end = body.find("}}", at);
    body.replace(at, end + 2 - at,
                 Asset("views/" + body.substr(at + prefix.size(), end - at - prefix.size()) + ".rml"));
  }
  return body;
}

struct Box {
  float left, top, right, bottom;
  float W() const { return right - left; }
  float H() const { return bottom - top; }
};

Box BoxOf(ui::Element* element) {
  const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Border);
  return {at.x, at.y, at.x + size.x, at.y + size.y};
}

bool Drawn(ui::Element* element) {
  return element && element->IsVisible(/*include_ancestors=*/true) && BoxOf(element).W() > 0.f &&
         BoxOf(element).H() > 0.f;
}

Contact Person(const std::string& id, const std::string& name) {
  Contact contact;
  contact.id = id;
  contact.display_name = name;
  contact.ids.push_back(pp::core::ContactId{pp::core::ContactIdKind::Account, "acct-" + id, true});
  return contact;
}

/** Where the pages are shown: a phone's window, or a tablet's split (the rail, the list, the detail column). */
struct Layout {
  const char* name;
  ColumnLayout columns;
  int width;
  int height;
};

constexpr Layout kPhone{"phone", ColumnLayout::Stacked, 390, 844};
constexpr Layout kTablet{"tablet", ColumnLayout::Split, 1180, 820};

class NewGroupPagesTest : public testing::TestWithParam<Layout> {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetRenderInterface(&render_);
    ui::SetSystemInterface(&clock_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/LatoLatin-Regular.ttf"));
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", true));
    context_ = ui::CreateContext("new-group-pages-test", {GetParam().width, GetParam().height});
    ASSERT_NE(context_, nullptr);

    const std::vector<Contact> people = {Person("ann", "Ann"), Person("bo", "Bo"), Person("cy", "Cy")};
    MessagingContactsPorts contacts;
    contacts.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      return view;
    };
    contacts.list_contacts = [people]() { return Roe<std::vector<Contact>>(people); };
    contacts.get_contact = [people](const std::string& id) {
      for (const Contact& contact : people) {
        if (contact.id == id) {
          return Roe<std::optional<Contact>>(std::optional<Contact>(contact));
        }
      }
      return Roe<std::optional<Contact>>(std::optional<Contact>());
    };
    picker_.BindContactsPorts(contacts);
    MessagingPeoplePickerPorts ports;
    ports.create_group = [this](const std::string& title, const std::vector<std::string>& ids) {
      made_.push_back(title + ":" + std::to_string(ids.size()));
      Thread thread;
      thread.id = "t-new";
      thread.kind = ThreadKind::Group;
      return Roe<Thread>(thread);
    };
    picker_.BindPickerPorts(ports);
    UnlockEnsurePorts unlock;
    unlock.ensure_unlocked = [](std::function<void(bool)> done) { done(true); };
    picker_.BindUnlockEnsure(unlock);
    ShellNavigationPorts navigation;
    navigation.push_page = [this](const PaneSpec& spec) {
      pushed_.push_back(spec.key);
      return static_cast<int>(pushed_.size());
    };
    navigation.push_layer = [this](const PaneSpec& spec) {
      layers_.push_back(spec.key);
      return 1;
    };
    picker_.BindShellNavigation(navigation);
    ASSERT_TRUE(picker_.RegisterModel(context_));
  }

  void TearDown() override {
    if (document_) {
      document_->Close();
    }
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext("new-group-pages-test");
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  /** The shell as ShellLayoutRml draws it with the pages pushed so far over the Chats list, their views in them. */
  void LoadShell() {
    if (document_) {
      document_->Close();
      document_ = nullptr;
      context_->Update();
    }
    ShellState state;
    state.column_layout = GetParam().columns;
    state.rail = GetParam().columns == ColumnLayout::Split;
    state.nav_tab = NavTab::Sessions;
    state.panes.push_back({.spec = {.key = "sidebar", .rml_path = "views/sidebar.rml"}, .id = 1});
    for (size_t i = 0; i < pushed_.size(); ++i) {
      PaneState page;
      page.spec.key = pushed_[i];
      page.spec.role = PaneRole::Transient;
      page.id = static_cast<int>(i) + 1;
      ShellLayout::Stack(state).PushPage(page);
    }
    std::string root = ShellLayoutRml(state, false, "").ShellRoot();
    root = std::regex_replace(root, std::regex(" data-model=\"window\""), "");
    for (const std::string& key : pushed_) {
      const std::string empty = "id=\"pane-body-" + key + "\"></div>";
      for (size_t at = root.find(empty); at != std::string::npos; at = root.find(empty, at + 1)) {
        root.replace(at, empty.size(), "id=\"pane-body-" + key + "\">" + View(key) + "</div>");
      }
    }
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") + "</style></head><body class=\"shell-body " +
        (state.rail ? "shell-body--rail" : "shell-body--capsule") +
        "\" style=\"padding: 0; font-family: Inter; font-size: 15dp; width: " + std::to_string(GetParam().width) +
        "dp; height: " + std::to_string(GetParam().height) +
        "dp;\"><div id=\"shell-root\" class=\"shell-root\" style=\"width: 100%; height: 100%;\">" +
        LocalizationService::Instance().LocalizeText(root) + "</div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    for (int i = 0; i < 3; ++i) {
      clock_.now += 1.0 / 60.0;
      context_->Update();
    }
  }

  /** The top page's pane: the phone's top layer, or the split's detail column. */
  ui::Element* TopPage() {
    return document_->GetElementById(GetParam().columns == ColumnLayout::Split ? "shell-column-page"
                                                                               : "shell-transient-layer");
  }
  std::vector<ui::Element*> DrawnIn(ui::Element* root, const char* selector) {
    ui::ElementList found;
    root->QuerySelectorAll(found, selector);
    std::vector<ui::Element*> drawn;
    for (ui::Element* element : found) {
      if (Drawn(element)) {
        drawn.push_back(element);
      }
    }
    return drawn;
  }
  /** Inside `page` and the window, the page's 16dp in from its sides and bottom in every layout: drawn, not cut off
      and not on an edge. */
  void ExpectWithin(ui::Element* element, const Box& page, const char* what) {
    ASSERT_TRUE(Drawn(element)) << what;
    const Box box = BoxOf(element);
    constexpr float kSide = 16.f;
    EXPECT_GE(box.left, page.left + kSide - 0.5f) << what;
    EXPECT_LE(box.right, page.right - kSide + 0.5f) << what;
    EXPECT_GE(box.top, page.top - 0.5f) << what;
    EXPECT_LE(box.bottom, std::min(page.bottom, static_cast<float>(GetParam().height)) - kSide + 0.5f) << what;
  }

  NullRender render_;
  TestClock clock_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  PeoplePickerController picker_;
  std::vector<std::string> pushed_;
  std::vector<std::string> layers_;
  std::vector<std::string> made_;
};

TEST_P(NewGroupPagesTest, ThePickThenTheNameArePagesWithTheSameFlowInEveryLayout) {
  pushed_.push_back("new_chat"); // New chat's "New group"
  picker_.OpenFree();
  ASSERT_EQ(pushed_, (std::vector<std::string>{"new_chat", "people_picker"})) << "a page over New chat";
  EXPECT_TRUE(layers_.empty()) << "no sheet";
  LoadShell();
  ui::Element* page = TopPage();
  ASSERT_NE(page, nullptr);
  const Box p = BoxOf(page);
  if (GetParam().columns == ColumnLayout::Split) {
    EXPECT_GT(p.left, 64.f + 200.f) << "in the detail column, beside the rail and the list";
  } else {
    EXPECT_NEAR(p.W(), static_cast<float>(GetParam().width), 0.5f) << "the whole window";
  }

  // Everyone listed in full, one under the other, then Cancel and Next on the page.
  const std::vector<ui::Element*> rows = DrawnIn(page, ".people-picker-row");
  ASSERT_EQ(rows.size(), 3u);
  for (size_t i = 0; i < rows.size(); ++i) {
    ExpectWithin(rows[i], p, "a person's row");
    EXPECT_GE(BoxOf(rows[i]).H(), 44.f);
    if (i > 0) {
      EXPECT_GE(BoxOf(rows[i]).top, BoxOf(rows[i - 1]).bottom - 0.5f) << "under the one before";
    }
  }
  ExpectWithin(DrawnIn(page, ".people-picker-search-field").front(), p, "the search");
  std::vector<ui::Element*> buttons = DrawnIn(page, ".people-picker-footer-actions .btn");
  ASSERT_EQ(buttons.size(), 2u) << "Cancel and the pick's button";
  for (ui::Element* button : buttons) {
    ExpectWithin(button, p, "a footer button");
  }
  EXPECT_GE(BoxOf(buttons[0]).top, BoxOf(rows.back()).bottom) << "under the list";

  rows[0]->Click();
  rows[1]->Click();
  context_->Update();
  EXPECT_EQ(buttons[1]->GetInnerRML().find("Next") != std::string::npos, true) << buttons[1]->GetInnerRML();
  buttons[1]->Click(); // Next
  ASSERT_EQ(pushed_.back(), PeoplePickerController::kNamePageKey) << "the name, pushed over the pick";
  EXPECT_TRUE(layers_.empty());

  LoadShell();
  page = TopPage();
  ASSERT_NE(page, nullptr);
  const Box n = BoxOf(page);
  ExpectWithin(DrawnIn(page, ".people-picker-name-field .field").front(), n, "the name's field");
  EXPECT_EQ(DrawnIn(page, ".people-picker-member-chip").size(), 2u) << "who is in it";
  buttons = DrawnIn(page, ".people-picker-footer-actions .btn");
  ASSERT_EQ(buttons.size(), 1u) << "Create; its back is the stack's";
  ExpectWithin(buttons[0], n, "Create");
  buttons[0]->Click();
  ASSERT_EQ(made_.size(), 1u) << "the group is made";
  EXPECT_EQ(made_[0].substr(made_[0].rfind(':')), ":2");
}

INSTANTIATE_TEST_SUITE_P(Layouts, NewGroupPagesTest, testing::Values(kPhone, kTablet),
                         [](const testing::TestParamInfo<Layout>& info) { return std::string(info.param.name); });

} // namespace
} // namespace pbr
