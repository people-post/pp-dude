// Files reaching the send preview by a drop as their own part (AttachDropPaste), driven through a fake host: the hint
// over the chat while files are dragged, gone when the drag ends, when the app locks or when the preview page opens
// under it; a drop while locked takes nothing and says nothing; a drop with no known place says so. (The intake's own
// decisions: AttachIntakeTest; the wiring: PasteWiringTest, DropWiringTest.)
#include "present/chat/AttachDropPaste.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeIntakeHost : public AttachDropPasteHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  const std::string& ActiveThreadId() const override { return thread; }
  bool InAiComposerContext() const override { return false; }
  uint64_t MessagingSession() const override { return 1; }
  AttachState IntakeState() const override { return state; }
  std::string IntakeChatId() const override { return thread; }
  bool IntakeOpenItems(const std::string& thread_id, std::vector<AttachPlannedItem>) override {
    opened.push_back(thread_id);
    return true;
  }
  bool IntakeChatPaneContains(DropUiPoint) const override { return inside; }
  void IntakeToast(const std::string& text) override { toasts.push_back(text); }

  std::string thread = "chat-1";
  AttachState state; // all clear
  bool inside = true;
  std::vector<std::string> opened, toasts;
};

class AttachDropPasteTest : public ::testing::Test {
protected:
  void SetUp() override {
    chat_.thread_title = "Ada";
    intake_.BindDropHint([this](const std::string& text, const std::optional<NameWords>&) { hints_.push_back(text); });
  }

  FakeIntakeHost host_;
  ChatScreenState chat_;
  AttachDropPaste intake_{host_, chat_};
  std::vector<std::string> hints_;
};

TEST_F(AttachDropPasteTest, TheHintShowsOverTheChatAndGoesWhenTheDragEnds) {
  intake_.OnDropHover(DropUiPoint{10, 10});
  ASSERT_EQ(hints_.size(), 1u);
  EXPECT_FALSE(hints_.back().empty());
  intake_.OnDropHover(std::nullopt);
  ASSERT_EQ(hints_.size(), 2u);
  EXPECT_TRUE(hints_.back().empty());
}

TEST_F(AttachDropPasteTest, TheHintGoesWhenTheAppLocksOrThePreviewOpensUnderIt) {
  intake_.OnDropHover(DropUiPoint{10, 10});
  intake_.Update();
  EXPECT_EQ(hints_.size(), 1u) << "nothing changed: the hint stays";
  host_.state.preview_open = true;
  intake_.Update();
  ASSERT_EQ(hints_.size(), 2u);
  EXPECT_TRUE(hints_.back().empty());

  host_.state = AttachState{};
  intake_.OnDropHover(DropUiPoint{10, 10});
  host_.state.ready = false;
  intake_.Update();
  EXPECT_TRUE(hints_.back().empty());
  intake_.Update();
  EXPECT_EQ(hints_.size(), 4u) << "hidden once";
}

TEST_F(AttachDropPasteTest, ADropWhileLockedTakesNothingAndOneWithNoPlaceSaysSo) {
  host_.state.ready = false;
  intake_.OnFilesDropped({"/tmp/a.png"}, DropUiPoint{10, 10});
  EXPECT_TRUE(host_.toasts.empty()) << "locked: nothing is said";
  EXPECT_TRUE(host_.opened.empty());

  host_.state = AttachState{};
  intake_.OnFilesDropped({"/tmp/a.png"}, std::nullopt);
  EXPECT_EQ(host_.toasts.size(), 1u);
  host_.inside = false;
  intake_.OnFilesDropped({"/tmp/a.png"}, DropUiPoint{500, 10});
  EXPECT_EQ(host_.toasts.size(), 2u) << "dropped outside the chat";
  EXPECT_TRUE(host_.opened.empty());
}

} // namespace
} // namespace pp::dude::present
