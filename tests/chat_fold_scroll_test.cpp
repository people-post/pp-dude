// Show more / Show less on a long message (view/chat/TextFold.h) changes its bubble's height under the person's hand:
// the bubble's top stays where it is on screen (Show more, even on the newest message with the view on the bottom), and
// Show less pressed far down a long message brings the bubble's top into view. The real chat.rml on the real
// stylesheets (as chat_transcript_first_screen_test.cpp); the rows are drawn by RenderTranscript with MessageFolds'
// folding, and a toggle runs what ChatController::ToggleFold runs: MessageFolds::Toggle,
// ChatTranscriptScroller::KeepRowInPlace, then the display sync's row steps. ChatController cannot be built in a unit
// test, so its calls are read from its source (as chat_picture_wiring_test.cpp does).
#include "present/chat/ChatTranscriptScroller.h"
#include "present/chat/MessageFolds.h"
#include "present/chat/TranscriptRml.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/DataModelHost.h"
#include "i18n/LocalizationService.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <optional>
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

std::string Asset(const char* relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

std::string Lines(const int n) {
  std::string text;
  for (int i = 1; i <= n; ++i) {
    text += (i > 1 ? "\n" : "") + std::string("line ") + std::to_string(i);
  }
  return text;
}

constexpr int kWidth = 390;
constexpr int kHeight = 844;
constexpr const char* kThread = "chat-1";

class ChatFoldScrollTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    // The bubbles' text is laid out in lines, so folding changes their height.
    ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/Inter-Regular.ttf", true));
    context = ui::CreateContext("chat-fold-scroll-test", {kWidth, kHeight});
    ASSERT_NE(context, nullptr);
    ASSERT_TRUE(DataModelHost::Instance().Register(context, "chat", [this](ui::DataModelConstructor& ctor) {
      BindChatScreenState(ctor, state);
      ctor.BindEventCallback("messages_scroll", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
        if (scroller) {
          scroller->OnMessagesScroll();
        }
      });
    }));
    const std::string chat_body = LocalizationService::Instance().LocalizeText(Asset("views/chat.rml"));
    const std::string rml = "<rml><head><style>" + Asset("themes/components.rcss") + Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
                            "<div style=\"position: absolute; top: 0; left: 0; width: " +
                            std::to_string(kWidth) + "dp; height: " + std::to_string(kHeight) +
                            "dp;\">"
                            "<div class=\"shell-layer shell-layer-base shell-layer-compact\" id=\"shell-base-layer\">"
                            "<div class=\"shell-chat-overlay\" id=\"shell-chat-overlay\">"
                            "<div class=\"shell-pane-body\" id=\"pane-body-chat\">" +
                            chat_body + "</div></div></div></div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();

    scroller = std::make_unique<ChatTranscriptScroller>(
        context,
        ChatTranscriptScroller::View{state.show_jump_to_latest, state.jump_to_latest_count, state.messages,
                                     state.has_turns},
        messaging_ready);
    ChatTranscriptScroller::StoreReads reads;
    reads.active_thread_id = []() { return std::string(kThread); };
    reads.has_messages_before = [](const std::string&, int64_t) { return false; };
    scroller->BindStoreReads(std::move(reads));
    // The chat view's rows of a chat with people, as ChatController::BuildMessageRows draws them.
    scroller->SetRowBuilder([this](const std::string&, std::optional<int64_t>, std::optional<int64_t>) {
      std::vector<TranscriptRow> entries;
      for (const ThreadMessage& message : messages) {
        TranscriptRow entry;
        entry.message = message;
        entries.push_back(std::move(entry));
      }
      return RenderTranscript(entries, TranscriptFacts{}, std::nullopt, {}, folds.Folding(/*people_chat=*/true));
    });
    scroller->SetDirtyTurns([]() { DirtyChatTurns(); });
  }
  void TearDown() override {
    scroller.reset();
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext("chat-fold-scroll-test");
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  /** `count` short messages, with a long one (`long_lines` lines, id "long") after the first `long_at`. */
  void Fill(const int count, const int long_at, const int long_lines) {
    for (int i = 0; i < count; ++i) {
      if (i == long_at) {
        messages.push_back(Text("long", i, Lines(long_lines)));
      } else {
        messages.push_back(Text("m" + std::to_string(i), i, "message " + std::to_string(i)));
      }
    }
  }
  static ThreadMessage Text(const std::string& id, const int order, const std::string& text) {
    ThreadMessage message;
    message.id = id;
    message.thread_id = kThread;
    message.sender_contact_id = order % 2 == 0 ? "peer-1" : kLocalSelfContactId;
    message.content_type = ChatContentType::Text;
    message.text = text;
    message.timestamp = 1'700'000'000'000 + order * 60'000;
    message.display_order = order;
    return message;
  }
  /** ChatController::SyncDisplayFromThread's row steps. */
  void Sync() {
    const bool changed = scroller->BeginDisplaySync(kThread, 0);
    const std::string prev_tail = state.messages.empty() ? std::string() : state.messages.back().message_id.c_str();
    const size_t prev_count = state.messages.size();
    state.messages = scroller->Rows(kThread, scroller->LoadedMinDisplayOrder(), scroller->LoadedMaxDisplayOrder());
    state.has_turns = !state.messages.empty();
    scroller->EndDisplaySync(changed, prev_tail, prev_count);
    DirtyChatTurns();
  }
  /** Show more / Show less on `id`: what ChatController::ToggleFold does. `keep_in_place`: false leaves the scroller
   *  out (what the view did without it). */
  void Toggle(const std::string& id, const bool keep_in_place = true) {
    const bool opened = folds.Toggle(id);
    if (keep_in_place) {
      scroller->KeepRowInPlace(id, /*top_in_view=*/!opened);
    }
    Sync();
    Frames(8);
  }
  void Frames(const int n) {
    for (int frame = 0; frame < n; ++frame) {
      context->Update();
      scroller->ApplyPolicy();
    }
  }
  ui::Element* Messages() { return document->GetElementById("chat-messages"); }
  float MaxTop() { return std::max(0.f, Messages()->GetScrollHeight() - Messages()->GetClientHeight()); }
  /** Where a row's top is drawn, from the transcript's top edge (negative: above the view). */
  float RowTopOnScreen(const std::string& id) {
    ui::Element* row = document->QuerySelector(("[message-id=\"" + id + "\"]").c_str());
    EXPECT_NE(row, nullptr) << id;
    return row ? row->GetAbsoluteOffset(ui::BoxArea::Border).y - Messages()->GetAbsoluteOffset(ui::BoxArea::Border).y
               : 0.f;
  }
  std::string RowRml(const std::string& id) const {
    for (const MessageDisplayRow& row : state.messages) {
      if (id == row.message_id.c_str()) {
        return row.content_rml.c_str();
      }
    }
    return {};
  }
  /** The person drags the transcript to `top` (its scroll event runs OnMessagesScroll), and a frame goes by. */
  void ScrollTo(const float top) {
    Messages()->SetScrollTop(top);
    Frames(2);
  }

  NullRender renderer;
  std::unique_ptr<ChatTranscriptScroller> scroller;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ChatScreenState state;
  bool messaging_ready = true;
  std::vector<ThreadMessage> messages;
  MessageFolds folds;
};

TEST_F(ChatFoldScrollTest, ShowMoreOnTheNewestMessageKeepsItsTopWhereItWasNotTheBottom) {
  Fill(40, 39, 40);
  Sync();
  Frames(10);
  ASSERT_TRUE(RowRml("long").find(ViewText("chat.fold.more")) != std::string::npos);
  ASSERT_NEAR(Messages()->GetScrollTop(), MaxTop(), 1.f) << "opened on its newest message";
  const float top_before = RowTopOnScreen("long");

  Toggle("long");
  EXPECT_NE(RowRml("long").find(ViewText("chat.fold.less")), std::string::npos);
  EXPECT_NEAR(RowTopOnScreen("long"), top_before, 1.f) << "the bubble's top moved";
  EXPECT_LT(Messages()->GetScrollTop(), MaxTop() - 100.f) << "the view followed the bottom past the opened text";

  // Folded again at the end: back on the bottom, the bubble's top still where it was.
  Toggle("long");
  EXPECT_NEAR(RowTopOnScreen("long"), top_before, 1.f);
  EXPECT_NEAR(Messages()->GetScrollTop(), MaxTop(), 1.f);
}

TEST_F(ChatFoldScrollTest, WithoutKeepingItInPlaceTheBottomWouldBeFollowed) {
  // The case KeepRowInPlace is for: a pinned view follows the bottom, and the opened bubble's top leaves the screen.
  Fill(40, 39, 40);
  Sync();
  Frames(10);
  const float top_before = RowTopOnScreen("long");
  Toggle("long", /*keep_in_place=*/false);
  EXPECT_LT(RowTopOnScreen("long"), top_before - 100.f);
}

TEST_F(ChatFoldScrollTest, ShowMoreInTheMiddleKeepsTheBubbleTopAndTheRowsAboveIt) {
  Fill(60, 30, 40);
  Sync();
  Frames(10);
  ScrollTo(std::max(0.f, Messages()->GetScrollTop() + RowTopOnScreen("long") - 200.f));
  const float top_before = RowTopOnScreen("long");
  ASSERT_NEAR(top_before, 200.f, 2.f);
  const float above_before = RowTopOnScreen("m29");

  Toggle("long");
  EXPECT_NEAR(RowTopOnScreen("long"), top_before, 1.f);
  EXPECT_NEAR(RowTopOnScreen("m29"), above_before, 1.f);
}

TEST_F(ChatFoldScrollTest, ShowLessFarDownALongMessageBringsItsTopIntoView) {
  Fill(60, 30, 80);
  folds.Toggle("long"); // shown whole
  Sync();
  Frames(10);
  ASSERT_NE(RowRml("long").find(ViewText("chat.fold.less")), std::string::npos);
  // Read down to near the end of the long message: its top is far above the view.
  ScrollTo(Messages()->GetScrollTop() + RowTopOnScreen("long") + 1200.f);
  ASSERT_LT(RowTopOnScreen("long"), -1000.f);

  Toggle("long");
  EXPECT_NE(RowRml("long").find(ViewText("chat.fold.more")), std::string::npos);
  const float top = RowTopOnScreen("long");
  EXPECT_GE(top, -1.f) << "the folded bubble is above the view";
  EXPECT_LT(top, Messages()->GetClientHeight() / 2.f);
}

TEST_F(ChatFoldScrollTest, ShowLessWithTheTopInViewKeepsTheTopWhereItWas) {
  Fill(60, 30, 40);
  folds.Toggle("long");
  Sync();
  Frames(10);
  ScrollTo(std::max(0.f, Messages()->GetScrollTop() + RowTopOnScreen("long") - 150.f));
  const float top_before = RowTopOnScreen("long");
  ASSERT_NEAR(top_before, 150.f, 2.f);

  Toggle("long");
  EXPECT_NEAR(RowTopOnScreen("long"), top_before, 1.f);
}

std::string ControllerFunction(const std::string& signature) {
  std::ifstream in(std::string(PP_SOURCE_DIR) + "/src/present/chat/ChatController.cpp", std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string source = out.str();
  source.erase(std::remove(source.begin(), source.end(), '\r'), source.end());
  const size_t at = source.find("\n" + signature);
  const size_t close = at == std::string::npos ? at : source.find("\n}\n", at);
  EXPECT_NE(close, std::string::npos) << signature;
  return close == std::string::npos ? std::string() : source.substr(at, close - at);
}

bool Has(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

// The steps above only work where ChatController calls them: deleting one of these calls fails here.
TEST(ChatFoldWiringTest, TheChatControllerFoldsTogglesAndRevealsWhereItMust) {
  // Folded only in the chat view of a chat with people.
  const std::string rows = ControllerFunction("std::vector<MessageDisplayRow> ChatController::BuildMessageRows(");
  EXPECT_TRUE(Has(rows, "folds_.Folding(remember_drawn && ")) << rows;
  EXPECT_TRUE(Has(rows, "LongTextsFold(thread_row->kind)")) << rows;
  EXPECT_TRUE(Has(rows, "presenter_.ViaNodeLabels(), folding, card_files)")) << rows;
  // The button: a pending upload's row is not a message.
  const std::string actions = ControllerFunction("ChatActions ChatController::MakeChatActions(");
  EXPECT_TRUE(Has(actions,
                  "a.toggle_fold = [this](const std::string& message_id) {\n    if "
                  "(IsPendingUploadRowId(message_id)) {\n      return;\n    }\n    ToggleFold(message_id);"))
      << actions;
  const std::string toggle = ControllerFunction("void ChatController::ToggleFold(");
  EXPECT_LT(toggle.find("scroller_.KeepRowInPlace(message_id"), toggle.find("SyncDisplayFromThread();")) << toggle;
  // A search hit and a quote's jump open a folded message before the jump.
  const std::string search = ControllerFunction("ChatTranscriptScroller::JumpResult ChatController::SearchJumpTo(");
  EXPECT_LT(search.find("folds_.RevealSearchHit("), search.find("scroller_.JumpToMessage(message_id)")) << search;
  const std::string quote = ControllerFunction("void ChatController::JumpToQuotedMessage(");
  EXPECT_LT(quote.find("folds_.RevealJumpTarget("), quote.find("scroller_.JumpToMessage(target_id)")) << quote;
  // The session's end forgets them.
  EXPECT_TRUE(Has(ControllerFunction("void ChatController::OnProfileDataReset("), "folds_.Clear();"));
}

} // namespace
} // namespace pbr
