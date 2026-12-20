// The node mark (Hongwei 2026-12-19): a person who receives on an independent node, their own or a friend's, has a small
// round mark on the avatar's lower right in the chats list, the contacts list, the contact page and the chat header. The
// markup is read from the shipped views; the mark is laid out with the real stylesheets in the phone and the wide layout.
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>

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

std::string Asset(const std::string& relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

/** The element that opens at `from` in `rml`, through its matching </div>. */
std::string DivAt(const std::string& rml, const size_t from) {
  int depth = 0;
  size_t at = from;
  while (at != std::string::npos) {
    const size_t open = rml.find("<div", at);
    const size_t close = rml.find("</div>", at);
    if (close == std::string::npos) {
      return {};
    }
    if (open != std::string::npos && open < close) {
      ++depth;
      at = open + 4;
    } else {
      --depth;
      at = close + 6;
      if (depth == 0) {
        return rml.substr(from, at - from);
      }
    }
  }
  return {};
}

/** The avatar and its mark as `view` ships them: the mark's host (or the header's tap box). */
std::string AvatarWithMark(const std::string& view, const std::string& opening) {
  const std::string rml = Asset("views/" + view);
  const size_t at = rml.find(opening);
  return at == std::string::npos ? std::string() : DivAt(rml, at);
}

struct Spot {
  const char* view;
  const char* opening; // the element that holds the avatar and the mark
  const char* avatar;  // the avatar's class
  const char* shown;   // the mark's data-if
};

constexpr Spot kSpots[] = {
    {"sidebar.rml", "<div class=\"avatar-mark-host\">", "chat-row-avatar",
     "session.uses_node && session.call_state == 0"},
    {"contacts.rml", "<div class=\"avatar-mark-host\">", "contacts-row-avatar-frame", "contact.uses_node"},
    {"contact_detail.rml", "<div class=\"avatar-mark-host\">", "contact-detail-avatar-frame", "selected.uses_node"},
    {"chat_bar.rml", "<div class=\"chat-header-avatar-hit\"", "chat-header-avatar", "thread_uses_node"},
};

TEST(AvatarNodeMarkMarkupTest, EachAvatarCarriesTheMarkOnlyWhenTheyUseANode) {
  for (const Spot& spot : kSpots) {
    SCOPED_TRACE(spot.view);
    const std::string host = AvatarWithMark(spot.view, spot.opening);
    ASSERT_FALSE(host.empty());
    const size_t avatar = host.find(std::string("<div class=\"") + spot.avatar + "\"");
    const size_t mark = host.find("<span class=\"node-mark\"");
    ASSERT_NE(avatar, std::string::npos) << "the mark sits with the avatar";
    ASSERT_NE(mark, std::string::npos);
    EXPECT_GT(mark, avatar) << "after the avatar, so it draws over its corner";
    const std::string tag = host.substr(mark, host.find('>', mark) - mark);
    EXPECT_NE(tag.find(std::string("data-if=\"") + spot.shown + "\""), std::string::npos) << tag;
    EXPECT_NE(tag.find("title=\"{{i18n:people.uses_node}}\""), std::string::npos) << "its words, for a pointer";
    EXPECT_NE(host.find("../icons/v2/server-fill.svg", mark), std::string::npos);
    const std::string view = Asset("views/" + std::string(spot.view));
    EXPECT_EQ(view.find("class=\"node-mark\"", view.find("class=\"node-mark\"") + 1), std::string::npos)
        << "one mark per view";
  }
}

constexpr const char* kContext = "avatar-node-mark-test";

class AvatarNodeMarkLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", true));
    context_ = ui::CreateContext(kContext, {1280, 800});
    ASSERT_NE(context_, nullptr);
    context_->ActivateTheme("light", true);
  }

  void TearDown() override {
    if (context_) {
      ui::RemoveContext(kContext);
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  /** `inner` inside `wrap_open` (closed by as many </div>) under a root with `root_class`, with the real stylesheets. */
  void Load(const std::string& root_class, const std::string& wrap_open, const int wraps, const std::string& inner) {
    std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                      Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") +
                      "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
                      "<div class=\"shell-body " +
                      root_class + "\" style=\"position: absolute; top: 0; left: 0; width: 400dp; height: 600dp;\">" +
                      wrap_open + inner;
    for (int i = 0; i < wraps; ++i) {
      rml += "</div>";
    }
    rml += "</div></body></rml>";
    if (document_) {
      document_->Close();
      context_->Update();
    }
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    context_->Update();
  }

  ui::Element* First(const char* cls) {
    ui::ElementList found;
    document_->GetElementsByClassName(found, cls);
    return found.empty() ? nullptr : found[0];
  }

  struct Box {
    float left, top, right, bottom;
  };
  static Box BoxOf(ui::Element* element) {
    const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Border);
    const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Border);
    return {at.x, at.y, at.x + size.x, at.y + size.y};
  }

  /** The mark is `size` round, shown, past the avatar's lower-right corner by `out` (and overlapping it). */
  void ExpectMarkOnCorner(const char* avatar_class, const float avatar, const float size, const float out) {
    ui::Element* face = First(avatar_class);
    ui::Element* mark = First("node-mark");
    ASSERT_NE(face, nullptr);
    ASSERT_NE(mark, nullptr);
    EXPECT_NE(mark->GetComputedValues().display(), ui::Style::Display::None);
    const Box a = BoxOf(face);
    const Box m = BoxOf(mark);
    EXPECT_FLOAT_EQ(a.right - a.left, avatar);
    EXPECT_FLOAT_EQ(m.right - m.left, size);
    EXPECT_FLOAT_EQ(m.bottom - m.top, size);
    EXPECT_FLOAT_EQ(m.right, a.right + out);
    EXPECT_FLOAT_EQ(m.bottom, a.bottom + out);
    EXPECT_FLOAT_EQ(mark->GetComputedValues().border_top_left_radius(), size / 2) << "round";
    const auto disc = mark->GetComputedValues().background_color();
    EXPECT_EQ(disc.red, 0x00);
    EXPECT_EQ(disc.green, 0x7a);
    EXPECT_EQ(disc.blue, 0xff) << "the accent";
  }

  NullRender renderer_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
};

TEST_F(AvatarNodeMarkLayoutTest, TheChatsRowsAvatarCarriesItOnItsCorner) {
  const std::string host = AvatarWithMark("sidebar.rml", kSpots[0].opening);
  Load("shell-layer-compact",
       "<div class=\"sidebar-panel\"><div class=\"sidebar-sessions\"><div class=\"sidebar-session\">", 3, host);
  ExpectMarkOnCorner("chat-row-avatar", 44.f, 16.f, 2.f);
  Load("shell-body--rail column--wide",
       "<div class=\"sidebar-panel\"><div class=\"sidebar-sessions\"><div class=\"sidebar-session\">", 3, host);
  ExpectMarkOnCorner("chat-row-avatar", 48.f, 16.f, 2.f);
}

TEST_F(AvatarNodeMarkLayoutTest, TheContactsRowsAvatarCarriesItOnItsCorner) {
  const std::string host = AvatarWithMark("contacts.rml", kSpots[1].opening);
  Load("shell-layer-compact", "<div class=\"contacts-row\">", 1, host);
  ExpectMarkOnCorner("contacts-row-avatar-frame", 44.f, 16.f, 2.f);
  Load("shell-body--rail column--wide", "<div class=\"contacts-row\">", 1, host);
  ExpectMarkOnCorner("contacts-row-avatar-frame", 44.f, 16.f, 2.f);
}

TEST_F(AvatarNodeMarkLayoutTest, TheContactPagesAvatarCarriesALargerOne) {
  const std::string host = AvatarWithMark("contact_detail.rml", kSpots[2].opening);
  const std::string page = "<div class=\"contact-detail-panel stack\"><div class=\"contact-detail-avatar-row row\">";
  Load("shell-layer-compact", page, 2, host);
  ExpectMarkOnCorner("contact-detail-avatar-frame", 96.f, 28.f, 0.f);
  Load("shell-body--rail column--wide", page, 2, host);
  ExpectMarkOnCorner("contact-detail-avatar-frame", 96.f, 28.f, 0.f);
  const auto ring = First("node-mark")->GetComputedValues().border_top_color();
  EXPECT_EQ(ring.red, 0xf2) << "ringed in the grouped page's grey";
  EXPECT_EQ(ring.blue, 0xf7);
}

TEST_F(AvatarNodeMarkLayoutTest, TheChatHeadersAvatarCarriesItOnItsCorner) {
  const std::string hit = AvatarWithMark("chat_bar.rml", kSpots[3].opening);
  const std::string bar = "<div class=\"shell-stack-bar\"><div class=\"chat-bar\"><div class=\"chat-header-main\">";
  Load("shell-layer-compact", bar, 3, hit);
  ExpectMarkOnCorner("chat-header-avatar", 40.f, 16.f, 2.f);
  Load("shell-body--rail column--wide", "<div class=\"chat-header-main\">", 1, hit);
  ExpectMarkOnCorner("chat-header-avatar", 40.f, 16.f, 2.f);
}

} // namespace
} // namespace pbr
