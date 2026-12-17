// The phone tab bar as the engine lays it out: the real nav_rail.rml phone branch, the real stylesheets and fonts, in
// the bar's own wrappers (ShellLayoutRml). The three segments (an icon over its word) sit in a glass capsule inside the
// 60dp band (6dp above each icon and below each word); the pill under the chosen one is as wide as a segment, starts at the segment it showed last and slides to
// the chosen one (TabPill, driven as ShellHost drives it); the capsule's layers let taps through to the segments.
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

#include <cmath>
#include <filesystem>
#include <fstream>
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
      ctor.Bind("layout_mode", &layout_mode);
      ctor.Bind("nav_tab", &tab);
      ctor.Bind("fonts_ready", &fonts_ready);
      ctor.Bind("nav_sessions_unread", &unread);
      ctor.Bind("nav_sessions_unread_display", &unread_display);
      ctor.BindEventCallback("select_nav_tab", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList& args) {
        picked = args.empty() ? "" : args[0].Get<ui::String>().c_str();
      });
    }));

    const std::string rail = Asset("views/nav_rail.rml");
    const size_t begin = rail.find("<div class=\"shell-nav-rail-inner\" data-if=\"layout_mode == 'compact'\">");
    const size_t end = rail.find("<div class=\"shell-nav-rail-inner\" data-if=\"layout_mode != 'compact'\">");
    ASSERT_NE(begin, std::string::npos);
    ASSERT_NE(end, std::string::npos);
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
    bar = Translated(rail.substr(begin, end - begin));
    tab_pill = {}; // a new window: no bar drawn before
    if (!from.empty()) {
      Mount(from);
      Frames(30); // the first bar settles
    }
    Mount(at);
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
  static ui::Vector2f At(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border); }
  static ui::Vector2f SizeOf(ui::Element* e) { return e->GetBox().GetSize(ui::BoxArea::Border); }
  static ui::Vector2f Centre(ui::Element* e) { return At(e) + SizeOf(e) * 0.5f; }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::String layout_mode = "compact";
  ui::String tab;
  bool fonts_ready = true;
  int unread = 3;
  ui::String unread_display = "3";
  std::string picked;
  std::string bar;
  pp::dude::view::TabPill tab_pill;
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
    EXPECT_FLOAT_EQ(At(capsule).y - At(band).y, 2.f) << "centred in the band";
    const float expected_width = std::min(width * 0.92f, 330.f);
    EXPECT_NEAR(SizeOf(capsule).x, expected_width, 0.5f);
    EXPECT_NEAR(At(capsule).x, (width - expected_width) / 2.f, 0.5f) << "centred across the window";
    EXPECT_EQ(At(material), At(capsule));
    EXPECT_EQ(SizeOf(material), SizeOf(capsule)) << "the material covers the capsule";
    EXPECT_TRUE(material->GetComputedValues().has_backdrop_filter()) << "frosted: the blur is on the material";

    const ui::ElementList segments = All("shell-nav-tab");
    ASSERT_EQ(segments.size(), 3u);
    for (ui::Element* segment : segments) {
      EXPECT_NEAR(SizeOf(segment).x, (SizeOf(capsule).x - 8.f) / 3.f, 0.5f) << "an equal share";
      EXPECT_FLOAT_EQ(SizeOf(segment).y, 48.f);
      EXPECT_FLOAT_EQ(At(segment).y, At(capsule).y + 4.f);
      // The icon over its word, both centred across the segment and inside it.
      ui::Element* icon = segment->QuerySelector("svg");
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
      const ui::ElementList words = All("shell-nav-tab");
      ASSERT_EQ(words.size(), 3u);
      const float start = At(words[from]).x;
      const float end = At(words[to]).x;
      EXPECT_NEAR(At(pill).x, start, 0.5f) << "drawn where the last bar's pill was, no slide back to it";
      EXPECT_TRUE(pill_waits) << "the shell keeps frames coming";
      Frames(1);
      EXPECT_NEAR(At(pill).x, start, 0.5f) << "held for its first frames";
      EXPECT_TRUE(pill_waits);

      Frames(7);
      EXPECT_FALSE(pill_waits) << "let go: the transition runs on its own";
      EXPECT_GT(std::abs(At(pill).x - start), 1.f) << "on its way";
      EXPECT_GT(std::abs(At(pill).x - end), 1.f);
      EXPECT_LT((At(pill).x - start) * (end - start), (end - start) * (end - start)) << "between the two";
      EXPECT_GT((At(pill).x - start) * (end - start), 0.f) << "towards the chosen one";
      Frames(16); // 0.4 s in all: the 0.28 s slide is over
      EXPECT_NEAR(At(pill).x, end, 0.5f) << "settled under the chosen segment";
    }
  }
}

TEST_F(TabCapsuleLayoutTest, ATapOnAWordReachesItThroughTheCapsule) {
  Load(390, "home");
  const ui::ElementList words = All("shell-nav-tab");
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
  ui::Element* icon = count->GetParentNode()->QuerySelector("svg");
  ASSERT_NE(icon, nullptr);
  EXPECT_GT(At(count).x + SizeOf(count).x, At(icon).x + SizeOf(icon).x) << "at the Chats icon's top right";
  EXPECT_LT(At(count).y, At(icon).y + SizeOf(icon).y / 2.f);
}

} // namespace
} // namespace pbr
