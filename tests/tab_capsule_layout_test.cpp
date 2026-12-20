// The phone tab bar as the engine lays it out: the real nav_rail.rml phone branch, the real stylesheets and fonts, in
// the bar's own wrappers (ShellLayoutRml). The three segments (an icon over its word) sit in a glass capsule inside the
// 66dp band (6dp above each icon and below each word); the pill under the chosen one is as wide as a segment, slides to
// a newly chosen one from wherever it is, through the bar's rebuilds, and swells when the chosen one is tapped again
// (TabPill, driven as ShellHost drives it); the capsule's layers let taps through to the segments.
#include "i18n/LocalizationService.h"
#include "view/ShellTypes.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/TabPill.h"

#include <ui/core/Core.h>
#include <ui/base/SystemInterface.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <sstream>
#include <string>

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

/** A clock the test moves, so a transition can be looked at part way. */
class TestClock : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return now; }
  double now = 0.0;
};

std::string AssetPath(const std::string& relative) {
  return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
}

std::string Asset(const std::string& relative) {
  std::ifstream in(AssetPath(relative), std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string Translated(std::string rml) {
  const std::regex key(R"(\{\{i18n:([^}]*)\}\})");
  std::smatch match;
  std::string out;
  while (std::regex_search(rml, match, key)) {
    out += match.prefix().str() + Tr(match[1].str());
    rml = match.suffix().str();
  }
  return out + rml;
}

constexpr const char* kContext = "tab-capsule-layout-test";
constexpr float kHeight = 844.f;

class TabCapsuleLayoutTest : public testing::Test {
protected:
  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  /** A live document with the bar mounted as the shell mounts it, showing `at`; with `from`, a bar showing `from` was
      mounted first and replaced by it (a tab switch). */
  void Load(const int width, const std::string& at, const std::string& from = "") {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/LatoLatin-Regular.ttf")));
    for (const char* file : {"fonts/Inter-Regular.ttf", "fonts/Inter-Bold.ttf"}) {
      ASSERT_TRUE(ui::LoadFontFace(AssetPath(file)));
    }
    context = ui::CreateContext(kContext, {width, static_cast<int>(kHeight)});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);

    tab = at;
    // The bindings the phone branch reads (ShellHost's window model has them all).
    ASSERT_TRUE(DataModelHost::Instance().Register(context, "window", [this](ui::DataModelConstructor& ctor) {
      ctor.Bind("column_layout", &column_layout);
      ctor.Bind("rail", &rail);
      ctor.Bind("sidebar_collapsed", &sidebar_collapsed);
      ctor.Bind("nav_sessions_call", &sessions_call);
      ctor.Bind("nav_contacts_unread", &contacts_unread);
      ctor.Bind("nav_contacts_unread_display", &unread_display);
      ctor.Bind("nav_tab", &tab);
      ctor.Bind("fonts_ready", &fonts_ready);
      ctor.Bind("nav_sessions_unread", &unread);
      ctor.Bind("nav_sessions_unread_display", &unread_display);
      ctor.BindEventCallback("select_nav_tab", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList& args) {
        picked = args.empty() ? "" : args[0].Get<ui::String>().c_str();
      });
    }));

    const std::string tabs = Asset("views/nav_rail.rml");
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0;\">"
        "<div class=\"shell-layer-compact\" data-model=\"window\" style=\"position: absolute; top: 0dp; left: 0dp; "
        "width: " +
        std::to_string(width) +
        "dp; height: 844dp;\"><div class=\"shell-bottom-chrome shell-bottom-chrome--frost\" id=\"shell-bottom-chrome\">"
        "<div class=\"shell-nav-rail shell-nav-rail--compact shell-nav-rail--capsule\" id=\"shell-nav-rail-mount\">"
        "</div></div></div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    Step(0.0);
    bar = Translated(tabs);
    tab_pill = pp::dude::view::TabPill(Now()); // a new window: no bar drawn before
    if (!from.empty()) {
      Mount(from);
      Frames(30); // the first bar settles
    }
    Mount(at);
  }

  /** The pill's clock: the engine's test clock. */
  std::function<pp::dude::view::TabPill::Clock::time_point()> Now() {
    return [this]() {
      return pp::dude::view::TabPill::Clock::time_point{} +
             std::chrono::duration_cast<pp::dude::view::TabPill::Clock::duration>(
                 std::chrono::duration<double>(clock.now));
    };
  }

  /** ShellHost::MountNavRail: the rail's markup set into its mount, then PlaceTabPill, before any update. */
  void Mount(const std::string& showing) {
    tab = showing;
    ui::Element* mount = document->GetElementById("shell-nav-rail-mount");
    ASSERT_NE(mount, nullptr);
    mount->SetInnerRML(bar);
    pill_waits = tab_pill.OnBarMounted(document, showing);
    Step(0.0);
  }

  void Step(const double seconds) {
    clock.now += seconds;
    context->Update();
    context->Update();
  }

  /** Frames at 60 per second (the engine takes a long gap between updates as a short one), each one ticking the pill
      as ShellHost::Update does. */
  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      pill_waits = tab_pill.OnFrame(document);
      Step(1.0 / 60.0);
    }
  }

  /** The segment's icon on screen: each has an outline and a filled one, one of them hidden (`data-if`). */
  static ui::Element* ShownIcon(ui::Element* segment) {
    ui::ElementList icons;
    segment->QuerySelectorAll(icons, "svg");
    for (ui::Element* icon : icons) {
      if (icon->IsVisible()) {
        return icon;
      }
    }
    return nullptr;
  }

  /** A frame drawn at the clock's time, as Frames draws each one before the clock moves on. */
  void DrawNow() {
    pill_waits = tab_pill.OnFrame(document);
    Step(0.0);
  }

  ui::Element* One(const char* cls) {
    ui::ElementList found;
    document->GetElementsByClassName(found, cls);
    return found.empty() ? nullptr : found.front();
  }
  ui::ElementList All(const char* cls) {
    ui::ElementList found;
    document->GetElementsByClassName(found, cls);
    return found;
  }
  /** The segments the capsule shows: the one list of tabs keeps the rail's own hidden in it (nav_rail.rml). */
  ui::ElementList Segments() {
    ui::ElementList shown;
    for (ui::Element* tab : All("shell-nav-tab")) {
      if (tab->IsVisible()) {
        shown.push_back(tab);
      }
    }
    return shown;
  }
  static ui::Vector2f At(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border); }
  static ui::Vector2f SizeOf(ui::Element* e) { return e->GetBox().GetSize(ui::BoxArea::Border); }
  static ui::Vector2f Centre(ui::Element* e) { return At(e) + SizeOf(e) * 0.5f; }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::String column_layout = "stacked";
  bool rail = false;
  bool sidebar_collapsed = false;
  bool sessions_call = false;
  int contacts_unread = 0;
  ui::String tab;
  bool fonts_ready = true;
  int unread = 3;
  ui::String unread_display = "3";
  std::string picked;
  std::string bar;
  pp::dude::view::TabPill tab_pill{Now()};
  bool pill_waits = false;
};

TEST_F(TabCapsuleLayoutTest, TheSegmentsSitInACapsuleInsideTheBand) {
  for (const int width : {320, 390, 430}) {
    SCOPED_TRACE(width);
    if (context) {
      TearDown();
      context = nullptr;
      initialized = false;
    }
    Load(width, "home");
    ui::Element* band = One("shell-nav-rail--capsule");
    ui::Element* capsule = One("shell-nav-rail-inner");
    ui::Element* material = One("shell-nav-capsule-material");
    ASSERT_NE(band, nullptr);
    ASSERT_NE(capsule, nullptr);
    ASSERT_NE(material, nullptr);
    EXPECT_FLOAT_EQ(SizeOf(band).y, pp::dude::view::ShellConfig{}.compact_nav_height_dp)
        << "the band the page insets count on";
    EXPECT_FLOAT_EQ(SizeOf(capsule).y, 56.f);
    EXPECT_FLOAT_EQ(At(capsule).y - At(band).y, 2.f) << "2dp from the band's top";
    EXPECT_FLOAT_EQ(At(band).y + SizeOf(band).y - (At(capsule).y + SizeOf(capsule).y), 8.f)
        << "8dp of space under it, above the home indicator";
    const float expected_width = std::min(width * 0.92f, 330.f);
    EXPECT_NEAR(SizeOf(capsule).x, expected_width, 0.5f);
    EXPECT_NEAR(At(capsule).x, (width - expected_width) / 2.f, 0.5f) << "centred across the window";
    EXPECT_EQ(At(material), At(capsule));
    EXPECT_EQ(SizeOf(material), SizeOf(capsule)) << "the material covers the capsule";
    EXPECT_TRUE(material->GetComputedValues().has_backdrop_filter()) << "frosted: the blur is on the material";

    const ui::ElementList segments = Segments();
    ASSERT_EQ(segments.size(), 3u);
    for (ui::Element* segment : segments) {
      EXPECT_NEAR(SizeOf(segment).x, (SizeOf(capsule).x - 8.f) / 3.f, 0.5f) << "an equal share";
      EXPECT_FLOAT_EQ(SizeOf(segment).y, 48.f);
      EXPECT_FLOAT_EQ(At(segment).y, At(capsule).y + 4.f);
      // The icon over its word, both centred across the segment and inside it.
      ui::Element* icon = ShownIcon(segment); // the outline, or the filled one on the chosen segment
      ui::Element* word = segment->QuerySelector(".shell-nav-tab-label");
      ASSERT_TRUE(icon && word);
      EXPECT_FLOAT_EQ(SizeOf(icon).y, 22.f);
      EXPECT_LE(At(icon).y + SizeOf(icon).y, At(word).y) << "the icon above the word";
      EXPECT_GE(At(icon).y, At(segment).y);
      EXPECT_LE(At(word).y + SizeOf(word).y, At(segment).y + SizeOf(segment).y);
      EXPECT_NEAR(At(icon).y - At(segment).y, 6.f, 0.5f) << "room above the icon";
      EXPECT_NEAR(At(segment).y + SizeOf(segment).y - (At(word).y + SizeOf(word).y), 6.f, 0.5f) << "and below the word";
      const float middle = At(segment).x + SizeOf(segment).x / 2.f;
      EXPECT_NEAR(At(icon).x + SizeOf(icon).x / 2.f, middle, 0.5f);
      EXPECT_NEAR(At(word).x + SizeOf(word).x / 2.f, middle, 0.5f);
      // The chosen one (Home here) filled and in the accent blue, icon and word; the others grey outlines.
      const bool chosen = segment->IsClassSet("shell-nav-tab--active");
      const std::string src = icon->GetAttribute<ui::String>("src", "").c_str();
      EXPECT_EQ(src.find("-fill.svg") != std::string::npos, chosen) << src;
      const ui::Colourb ink = chosen ? ui::Colourb(0x00, 0x7a, 0xff, 255) : ui::Colourb(0x8e, 0x8e, 0x93, 255);
      EXPECT_EQ(icon->GetComputedValues().image_color(), ink) << src;
      EXPECT_EQ(word->GetComputedValues().color(), ink) << src;
    }
    EXPECT_NEAR(At(segments[0]).x, At(capsule).x + 4.f, 0.5f);
    EXPECT_NEAR(At(segments[2]).x + SizeOf(segments[2]).x, At(capsule).x + SizeOf(capsule).x - 4.f, 0.5f);
  }
}

TEST_F(TabCapsuleLayoutTest, ThePillCoversTheChosenWord) {
  for (const char* at : {"home", "sessions", "me"}) {
    SCOPED_TRACE(at);
    if (context) {
      TearDown();
      context = nullptr;
      initialized = false;
    }
    Load(390, at);
    ui::Element* pill = One("shell-nav-pill");
    ASSERT_NE(pill, nullptr);
    ui::Element* chosen = One("shell-nav-tab--active");
    ASSERT_NE(chosen, nullptr);
    EXPECT_NEAR(At(pill).x, At(chosen).x, 0.5f);
    EXPECT_NEAR(At(pill).y, At(chosen).y, 0.5f);
    EXPECT_NEAR(SizeOf(pill).x, SizeOf(chosen).x, 0.5f);
    EXPECT_NEAR(SizeOf(pill).y, SizeOf(chosen).y, 0.5f);
  }
}

TEST_F(TabCapsuleLayoutTest, ANewPillStartsAtTheLastSegmentAndSlides) {
  // Every switch, either way: the pill leaves the segment it showed, wherever that is (Hongwei 2026-12-17: Me → Chats
  // slid in from Home).
  const char* tabs[] = {"home", "sessions", "me"};
  for (int from = 0; from < 3; ++from) {
    for (int to = 0; to < 3; ++to) {
      if (from == to) {
        continue;
      }
      SCOPED_TRACE(std::string(tabs[from]) + " -> " + tabs[to]);
      if (context) {
        TearDown();
        context = nullptr;
        initialized = false;
      }
      Load(390, tabs[to], tabs[from]);
      ui::Element* pill = One("shell-nav-pill");
      ASSERT_NE(pill, nullptr);
      const ui::ElementList words = Segments();
      ASSERT_EQ(words.size(), 3u);
      const float start = At(words[from]).x;
      const float end = At(words[to]).x;
      EXPECT_NEAR(At(pill).x, start, 0.5f) << "drawn where the last bar's pill was, no jump to the new one";
      EXPECT_TRUE(pill_waits) << "the shell keeps frames coming";

      Frames(8);
      const float along = (At(pill).x - start) / (end - start);
      EXPECT_GT(along, 0.05f) << "on its way";
      EXPECT_LT(along, 0.95f) << "not there yet";
      EXPECT_TRUE(pill_waits);
      Frames(16); // 0.4 s in all: the 0.28 s slide is over
      EXPECT_NEAR(At(pill).x, end, 0.5f) << "settled under the chosen segment";
      EXPECT_FALSE(pill_waits) << "at rest: no more frames asked";
      EXPECT_NEAR(SizeOf(pill).x, SizeOf(words[to]).x, 0.5f);
    }
  }
}

TEST_F(TabCapsuleLayoutTest, TheBarRebuiltMidSlideGoesOnFromWhereThePillIs) {
  Load(390, "sessions", "me"); // Me → Chats
  const auto pill_x = [this]() { return At(One("shell-nav-pill")).x; };
  const float start = At(Segments()[2]).x;
  const float end = At(Segments()[1]).x;
  Frames(6);
  DrawNow();
  const float before = pill_x();
  ASSERT_GT(std::abs(before - start), 1.f);
  ASSERT_GT(std::abs(before - end), 1.f);
  Mount("sessions"); // the shell rebuilds the bar mid-slide (any SyncLayout)
  EXPECT_NEAR(pill_x(), before, 1.5f) << "the new pill is drawn where the old one was, not back at a segment";
  EXPECT_TRUE(pill_waits);
  Frames(20);
  EXPECT_NEAR(pill_x(), end, 0.5f);

  // Another tab chosen mid-slide: from where the pill is then, not from a segment.
  Mount("home");
  Frames(6);
  DrawNow();
  const float midway = pill_x();
  Mount("me");
  EXPECT_NEAR(pill_x(), midway, 1.5f) << "turns where it is";
  Frames(6);
  EXPECT_GT(pill_x(), midway + 1.f) << "now towards Me";
  Frames(20);
  EXPECT_NEAR(pill_x(), At(Segments()[2]).x, 0.5f);
}

TEST_F(TabCapsuleLayoutTest, ATapOnTheChosenSegmentSwellsThePillAndItSettles) {
  Load(390, "sessions");
  ui::Element* pill = One("shell-nav-pill");
  ASSERT_NE(pill, nullptr);
  const ui::Vector2f rest = SizeOf(pill);
  // The width drawn: the laid-out width times the inline scale TabPill writes.
  const auto drawn_width = [this]() {
    ui::Element* now = One("shell-nav-pill");
    float scale = 1.f;
    if (const ui::Property* transform = now->GetLocalProperty("transform")) {
      EXPECT_EQ(std::sscanf(transform->ToString().c_str(), "scale(%f", &scale), 1) << transform->ToString();
    }
    return SizeOf(now).x * scale;
  };
  EXPECT_FALSE(pill_waits);
  pill_waits = tab_pill.OnPressedAgain(document);
  EXPECT_TRUE(pill_waits);
  Frames(6); // 0.1 s: the swell is full
  EXPECT_NEAR(drawn_width(), rest.x * pp::dude::view::TabPillMotion::kPressScale, 1.f)
      << "swollen like a pressed button";
  Mount("sessions"); // the rebuild the tap asks for: the swell stays
  Step(0.0);
  EXPECT_GT(drawn_width(), rest.x + 2.f) << "still swollen on the new pill";
  Frames(16);
  EXPECT_NEAR(drawn_width(), rest.x, 0.5f) << "settled back";
  EXPECT_FALSE(pill_waits);
  EXPECT_EQ(One("shell-nav-pill")->GetLocalProperty("transform"), nullptr) << "at rest it keeps no transform";
}

TEST_F(TabCapsuleLayoutTest, ATapOnAWordReachesItThroughTheCapsule) {
  Load(390, "home");
  const ui::ElementList words = Segments();
  ASSERT_EQ(words.size(), 3u);
  const char* names[] = {"home", "sessions", "me"};
  for (size_t i = 0; i < words.size(); ++i) {
    SCOPED_TRACE(names[i]);
    ui::Element* hit = context->GetElementAtPoint(Centre(words[i]));
    ASSERT_NE(hit, nullptr);
    while (hit != nullptr && !hit->IsClassSet("shell-nav-tab")) {
      hit = hit->GetParentNode();
    }
    EXPECT_EQ(hit, words[i]) << "not the pill or the material";
    words[i]->DispatchEvent(ui::EventId::Click, {});
    Step(0.0);
    EXPECT_EQ(picked, names[i]);
  }
}

TEST_F(TabCapsuleLayoutTest, TheChatsCountStaysInTheBand) {
  Load(390, "home");
  ui::Element* band = One("shell-nav-rail--capsule");
  ui::Element* count = One("badge-count--nav");
  ASSERT_NE(band, nullptr);
  ASSERT_NE(count, nullptr);
  EXPECT_GE(At(count).y, At(band).y) << "not cut by the band's top";
  ui::Element* icon = ShownIcon(count->GetParentNode());
  ASSERT_NE(icon, nullptr);
  EXPECT_GT(At(count).x + SizeOf(count).x, At(icon).x + SizeOf(icon).x) << "at the Chats icon's top right";
  EXPECT_LT(At(count).y, At(icon).y + SizeOf(icon).y / 2.f);
}

// The rail beside a stacked column (adaptive-layout AL003, a 600-763dp window): a push slides the page under it to the
// left, past the column's edge, and the rail stays over it (Hongwei 2026-12-18: the page was drawn over the rail). The
// page carries a layer's z-index, as the stack's pages do.
TEST(RailBesideStackTest, APageSlidingLeftGoesUnderTheRail) {
  NullRender renderer;
  TestClock clock;
  ui::SetRenderInterface(&renderer);
  ui::SetSystemInterface(&clock);
  ASSERT_TRUE(ui::Initialise());
  ui::Context* context = ui::CreateContext("rail-beside-stack-test", {700, 500});
  ASSERT_NE(context, nullptr);
  ui::ElementDocument* document = context->LoadDocumentFromMemory(
      "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
      "</style></head><body style=\"padding: 0; width: 700px; height: 500px;\">"
      "<div id=\"shell-columns\" class=\"shell-columns column--narrow input--touch\" style=\"position: absolute; "
      "top: 0; left: 0; width: 700px; height: 500px;\">"
      "<div id=\"rail\" class=\"shell-nav-rail shell-nav-rail--beside-stack\"></div>"
      "<div class=\"shell-stacked-column\"><div id=\"page\" style=\"position: absolute; top: 0; bottom: 0; "
      "left: -120px; width: 500px; z-index: 5;\"></div></div></div></body></rml>");
  ASSERT_NE(document, nullptr);
  document->Show();
  context->Update();
  const auto hit = [&](float x) {
    for (ui::Element* at = context->GetElementAtPoint({x, 250.f}); at; at = at->GetParentNode()) {
      if (at->GetId() == "rail" || at->GetId() == "page") {
        return at->GetId();
      }
    }
    return ui::String();
  };
  EXPECT_EQ(hit(30.f), "rail") << "the page's slid-out part is under the rail";
  EXPECT_EQ(hit(300.f), "page");
  ui::RemoveContext("rail-beside-stack-test");
  ui::Shutdown();
  ui::SetRenderInterface(nullptr);
  ui::SetSystemInterface(nullptr);
}

} // namespace
} // namespace pbr
