// A picker with steps on a phone (projects/nav-stacks § 4): the new-group pick in its page sheet, with the real view,
// stylesheets and shell markup, and the picker's own model. The sheet has no X of the shell's: the picker's own bar has
// Cancel at the left, the title centred and Next at the right, where the sheet's title row is; the steps' own title
// rows and buttons give way to it. Ticking two people and Next slides the name step in, with the back and Create in the
// bar; the back slides the pick back. Driven by taps on the drawn elements, with a clock the test moves.
#include "i18n/LocalizationService.h"
#include "present/contacts/PeoplePickerController.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellLayoutRml.h"
#include "core/directory/DirectoryWords.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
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

constexpr int kWidth = 390;
constexpr int kHeight = 844;
constexpr int kLayer = 7;

struct Box {
  float left, top, right, bottom;
  float W() const { return right - left; }
  float H() const { return bottom - top; }
  float MidX() const { return (left + right) / 2; }
};

Box BoxOf(ui::Element* element) {
  const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Border);
  return {at.x, at.y, at.x + size.x, at.y + size.y};
}

bool Drawn(ui::Element* element) {
  return element && element->IsVisible(/*include_ancestors=*/true) && BoxOf(element).W() > 0.f;
}

Contact Person(const std::string& id, const std::string& name) {
  Contact contact;
  contact.id = id;
  contact.display_name = name;
  contact.ids.push_back(pp::core::ContactId{pp::core::ContactIdKind::Account, "acct-" + id, true});
  return contact;
}

class PeoplePickerStepsPhoneTest : public testing::Test {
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
    context_ = ui::CreateContext("people-picker-steps-phone-test", {kWidth, kHeight});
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
    ShellNavigationPorts navigation;
    navigation.push_layer = [this](const PaneSpec& spec) {
      opened_ = spec;
      return kLayer;
    };
    navigation.close_layer = [this](int) { ++closed_; };
    picker_.BindShellNavigation(navigation);
    ASSERT_TRUE(picker_.RegisterModel(context_));
  }

  void TearDown() override {
    if (document_) {
      document_->Close();
    }
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext("people-picker-steps-phone-test");
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  /** The shell as ShellLayoutRml draws it on a phone with the picker's sheet open, the picker's view in the sheet. */
  void LoadShell() {
    ShellState state;
    state.column_layout = ColumnLayout::Stacked;
    state.rail = false;
    state.nav_tab = NavTab::Sessions;
    state.panes.push_back({.spec = {.key = "sidebar", .rml_path = "views/sidebar.rml"}, .id = 1});
    OverlayEntry layer;
    layer.id = kLayer;
    layer.key = opened_.key;
    layer.page_sheet = opened_.page_sheet;
    layer.own_bar = opened_.own_bar;
    state.overlay_stack.push_back(layer);
    std::string root = ShellLayoutRml(state, false, "").ShellRoot();
    root = std::regex_replace(root, std::regex(" data-model=\"window\""), "");
    const std::string empty = "id=\"overlay-body-" + std::to_string(kLayer) + "\"></div>";
    const size_t at = root.find(empty);
    ASSERT_NE(at, std::string::npos);
    root.replace(at, empty.size(),
                 "id=\"overlay-body-" + std::to_string(kLayer) + "\">" + View("people_picker") + "</div>");
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body class=\"shell-body shell-body--capsule\" style=\"padding: 0; "
                            "font-family: Inter; font-size: 15dp; width: " +
                            std::to_string(kWidth) + "dp; height: " + std::to_string(kHeight) +
                            "dp;\"><div id=\"shell-root\" class=\"shell-root\">" +
                            LocalizationService::Instance().LocalizeText(root) + "</div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    Frames(3);
  }

  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock_.now += 1.0 / 60.0;
      context_->Update();
      context_->Render(); // the engine works out transforms as it draws
    }
  }

  std::vector<ui::Element*> DrawnWithClass(const char* cls) {
    ui::ElementList found;
    document_->GetElementsByClassName(found, cls);
    std::vector<ui::Element*> drawn;
    for (ui::Element* element : found) {
      if (Drawn(element)) {
        drawn.push_back(element);
      }
    }
    return drawn;
  }
  ui::Element* Only(const char* cls) {
    const std::vector<ui::Element*> drawn = DrawnWithClass(cls);
    EXPECT_EQ(drawn.size(), 1u) << cls;
    return drawn.size() == 1 ? drawn.front() : nullptr;
  }
  ui::Element* First(const char* cls) {
    ui::ElementList found;
    document_->GetElementsByClassName(found, cls);
    return found.empty() ? nullptr : found.front();
  }
  /** A tap on the drawn row with this title. */
  void TapPerson(const std::string& name) {
    for (ui::Element* row : DrawnWithClass("people-picker-row")) {
      if (row->GetInnerRML().find(">" + name + "<") != std::string::npos) {
        row->Click();
        Frames(2);
        return;
      }
    }
    ADD_FAILURE() << "no row for " << name;
  }
  /** How far the engine moved `e` to the right of where it is laid out (its transform), in dp. */
  static float Shift(ui::Element* e) {
    const ui::Vector2f at = e->GetAbsoluteOffset(ui::BoxArea::Border);
    ui::Vector2f point = at;
    return e->Project(point) ? at.x - point.x : 0.f;
  }

  NullRender render_;
  TestClock clock_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  PeoplePickerController picker_;
  PaneSpec opened_;
  int closed_ = 0;
};

TEST_F(PeoplePickerStepsPhoneTest, TheNewGroupSheetHasItsOwnBarAndItsStepsSlideUnderIt) {
  picker_.OpenFree();
  EXPECT_TRUE(opened_.page_sheet);
  ASSERT_TRUE(opened_.own_bar) << "a picker with steps";
  LoadShell();

  ui::Element* sheet = First("shell-page-sheet");
  ASSERT_NE(sheet, nullptr);
  EXPECT_EQ(First("shell-page-sheet-close"), nullptr) << "no X of the shell's";
  const Box s = BoxOf(sheet);

  // The bar: where the sheet's title row is, 44dp under the top padding, Cancel and Next 16dp in from the sides.
  ui::Element* bar = Only("people-picker-bar");
  ASSERT_NE(bar, nullptr);
  const Box b = BoxOf(bar);
  EXPECT_NEAR(b.top, s.top + 16.f, 0.5f);
  EXPECT_NEAR(b.H(), 44.f, 0.5f);
  const std::vector<ui::Element*> words = DrawnWithClass("people-picker-bar-text");
  ASSERT_EQ(words.size(), 2u) << "Cancel and Next";
  EXPECT_EQ(words[0]->GetInnerRML(), "Cancel");
  EXPECT_EQ(words[1]->GetInnerRML(), "Select people") << "greyed, nothing ticked";
  EXPECT_TRUE(words[1]->IsClassSet("people-picker-bar-action--off"));
  EXPECT_NEAR(BoxOf(words[0]).left, s.left + 16.f, 0.5f);
  EXPECT_NEAR(BoxOf(words[1]).right, s.right - 16.f, 0.5f);
  ui::Element* title = Only("people-picker-bar-title");
  ASSERT_NE(title, nullptr);
  EXPECT_NEAR(BoxOf(title).MidX(), s.MidX(), 1.f) << "centred";
  EXPECT_LE(BoxOf(words[0]).right, BoxOf(title).left);
  EXPECT_LE(BoxOf(title).right, BoxOf(words[1]).left);
  EXPECT_TRUE(DrawnWithClass("people-picker-bar-back").empty()) << "no back on the first step";

  // The step's own title row and buttons give way to the bar; the search sits under it.
  EXPECT_TRUE(DrawnWithClass("people-picker-header").empty());
  EXPECT_TRUE(DrawnWithClass("people-picker-footer-actions").empty());
  ui::Element* search = Only("people-picker-search-field");
  ASSERT_NE(search, nullptr);
  EXPECT_GE(BoxOf(search).top, b.bottom);
  ui::Element* name = First("people-picker-name");
  ASSERT_NE(name, nullptr);
  EXPECT_NEAR(Shift(name), BoxOf(name).W(), 1.f) << "the name step waits off to the right";
  EXPECT_EQ(name->GetComputedValues().pointer_events(), ui::Style::PointerEvents::None);

  TapPerson("Ann");
  TapPerson("Bo");
  EXPECT_EQ(words[1]->GetInnerRML(), "Next");
  EXPECT_FALSE(words[1]->IsClassSet("people-picker-bar-action--off"));
  words[1]->Click(); // Next
  Frames(6);
  ui::Element* picker = First("people-picker");
  ASSERT_NE(picker, nullptr);
  EXPECT_TRUE(picker->IsClassSet("people-picker--at-name"));
  EXPECT_GT(Shift(name), 5.f) << "on its way in";
  EXPECT_LT(Shift(name), BoxOf(name).W() - 5.f);
  Frames(20);
  EXPECT_NEAR(Shift(name), 0.f, 0.5f);
  ui::Element* select = First("people-picker-select");
  EXPECT_NEAR(Shift(select), -0.3f * BoxOf(select).W(), 1.f) << "the pick sits 30% to the left under it";

  // The name step: the back (the sheet's quiet disc) at the left, Create at the right, the field under the bar.
  ui::Element* back = Only("people-picker-bar-back");
  ASSERT_NE(back, nullptr);
  EXPECT_LT(BoxOf(back).left, s.left + 16.f) << "the disc's 44dp target reaches past the 16dp side";
  const std::vector<ui::Element*> create = DrawnWithClass("people-picker-bar-text");
  ASSERT_EQ(create.size(), 1u) << "no Cancel";
  EXPECT_TRUE(create[0]->IsClassSet("people-picker-bar-action"));
  EXPECT_EQ(create[0]->GetInnerRML(), "Create group");
  EXPECT_NEAR(BoxOf(create[0]).right, s.right - 16.f, 0.5f);
  EXPECT_NEAR(BoxOf(Only("people-picker-bar-title")).MidX(), s.MidX(), 1.f);
  EXPECT_FALSE(Drawn(name->QuerySelector(".people-picker-footer"))) << "its Back and Create are the bar's";
  ui::Element* field = First("people-picker-name-field");
  ASSERT_NE(field, nullptr);
  EXPECT_GE(BoxOf(field).top, b.bottom);

  back->Click();
  Frames(26);
  EXPECT_FALSE(picker->IsClassSet("people-picker--at-name"));
  EXPECT_NEAR(Shift(select), 0.f, 0.5f);
  EXPECT_NEAR(Shift(name), BoxOf(name).W(), 1.f);
  EXPECT_EQ(DrawnWithClass("people-picker-bar-text").size(), 2u) << "Cancel and Next again";

  DrawnWithClass("people-picker-bar-text")[0]->Click(); // Cancel
  Frames(2);
  EXPECT_EQ(closed_, 1) << "Cancel closes the sheet";
}

} // namespace
} // namespace pbr
