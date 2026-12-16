#include "view/ListenerRegistrations.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <memory>
#include "view/types/Names.h"

// ListenerRegistrations: an owner's listeners come off when it says so or when it goes, and an element that went first
// is left alone (the shell's gestures and the AI dot outlived or predeceased their elements both ways).

namespace pp::dude::view {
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

/** Counts what it hears and each time the UI tells it a listener came off. */
class Spy : public ui::EventListener {
public:
  void ProcessEvent(ui::Event&) override { ++heard; }
  void OnDetach(ui::Element*) override { ++detached; }
  int heard = 0;
  int detached = 0;
};

class ListenerRegistrationsTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ASSERT_TRUE(ui::Initialise());
    context_ = ui::CreateContext("listener-registrations-test", {400, 400});
    ASSERT_NE(context_, nullptr);
    document_ = context_->LoadDocumentFromMemory("<rml><body><div id='a'/><div id='b'/></body></rml>");
    ASSERT_NE(document_, nullptr);
  }

  void TearDown() override {
    ui::RemoveContext("listener-registrations-test");
    ui::Shutdown();
    ui::SetRenderInterface(nullptr);
  }

  ui::Element* Find(const char* id) { return document_->GetElementById(id); }
  static void Click(ui::Element* element) { element->DispatchEvent(ui::EventId::Click, ui::Dictionary()); }

  NullRender renderer_;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
};

TEST_F(ListenerRegistrationsTest, ItsListenersComeOffWhenItGoes) {
  Spy spy;
  {
    ListenerRegistrations registrations(spy);
    registrations.Add(Find("a"), ui::EventId::Click);
    registrations.Add(document_, ui::EventId::Click, true);
    Click(Find("a"));
    EXPECT_EQ(spy.heard, 2) << "the element and the document's capture phase";
  }
  EXPECT_EQ(spy.detached, 2);
  Click(Find("a"));
  EXPECT_EQ(spy.heard, 2) << "nothing hears after the registrations went";
}

TEST_F(ListenerRegistrationsTest, RemoveTakesOffOnlyTheOneNamedByElementEventAndPhase) {
  Spy spy;
  ListenerRegistrations registrations(spy);
  registrations.Add(document_, ui::EventId::Click, true);
  registrations.Add(document_, ui::EventId::Click, false);
  registrations.Remove(document_, ui::EventId::Click, true);
  registrations.Remove(Find("b"), ui::EventId::Click); // never added: nothing happens
  Click(Find("a"));
  EXPECT_EQ(spy.heard, 1) << "the bubble-phase one stays";
  EXPECT_EQ(spy.detached, 1);
}

TEST_F(ListenerRegistrationsTest, AnElementThatWentFirstIsLeftAlone) {
  Spy spy;
  ListenerRegistrations registrations(spy);
  ui::Element* const a = Find("a");
  registrations.Add(a, ui::EventId::Click);
  registrations.Add(a, ui::EventId::Mousedown);
  {
    ui::ElementPtr gone = a->GetParentNode()->RemoveChild(a);
  } // a remount frees the element the owner still names
  EXPECT_EQ(spy.detached, 2) << "the UI took both off as the element went";
  registrations.Remove(a, ui::EventId::Click); // a stale pointer: matched by address, never read
  registrations.Clear();
  EXPECT_EQ(spy.detached, 2) << "nothing more to take off";
  // An owner that goes on attaching after a remount still hears its new element.
  registrations.Add(Find("b"), ui::EventId::Click);
  Click(Find("b"));
  EXPECT_EQ(spy.heard, 1);
}

} // namespace
} // namespace pp::dude::view
