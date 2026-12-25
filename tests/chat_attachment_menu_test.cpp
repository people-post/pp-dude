// A received attachment's way out in the message menu (DEV/PLAN-received-file-save-as.md step 4): "Save as…" on a
// computer for every attachment but a voice message; nothing for a text message. ChatMenus::ForRequest needs a live
// facade, so the items are built by the function it calls (AppendAttachmentExitActions) and its call is read from the
// source.
#include "present/chat/ChatMenus.h"

#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

/** The ids of the items a message menu gets for an attachment of `kind` (none: a text message). */
std::vector<std::string> ExitItems(const AttachmentLayout layout, const bool can_share_file,
                                   const std::optional<AttachmentExitKind> kind, int* ran = nullptr) {
  std::vector<ContextMenuAction> actions;
  const auto count = [ran]() {
    if (ran) {
      ++*ran;
    }
  };
  AppendAttachmentExitActions(actions, DecideMenuEntries(layout, can_share_file, kind), count, count);
  std::vector<std::string> ids;
  for (const ContextMenuAction& action : actions) {
    ids.push_back(action.id);
    if (ran && action.run) {
      action.run();
    }
  }
  return ids;
}

class ChatAttachmentMenuTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  }
  void TearDown() override { LocalizationService::Instance().SetPreferredLanguage("en"); }
};

TEST_F(ChatAttachmentMenuTest, TheDesktopOffersSaveAsForEveryReceivedAttachment) {
  for (const AttachmentExitKind kind : {AttachmentExitKind::Picture, AttachmentExitKind::Video,
                                        AttachmentExitKind::AudioFile, AttachmentExitKind::File}) {
    int ran = 0;
    EXPECT_EQ(ExitItems(AttachmentLayout::Desktop, false, kind, &ran), std::vector<std::string>{"save_attachment_as"});
    EXPECT_EQ(ran, 1) << "the item runs the save";
  }
  std::vector<ContextMenuAction> actions;
  AppendAttachmentExitActions(actions, DecideMenuEntries(AttachmentLayout::Desktop, false, AttachmentExitKind::File),
                              {}, {});
  ASSERT_EQ(actions.size(), 1u);
  EXPECT_EQ(actions[0].label, "存储为…");
}

TEST_F(ChatAttachmentMenuTest, NoSaveAsForATextOrVoiceMessageOrOnAPhone) {
  EXPECT_TRUE(ExitItems(AttachmentLayout::Desktop, false, std::nullopt).empty()) << "a text message";
  EXPECT_TRUE(ExitItems(AttachmentLayout::Desktop, false, AttachmentExitKind::Voice).empty())
      << "an in-app voice message";
  EXPECT_TRUE(ExitItems(AttachmentLayout::Phone, false, AttachmentExitKind::File).empty());
}

// Phones (iOS, iPadOS, Android: PlatformCanShareFile): "Share…" for every received attachment, never "Save as…".
TEST_F(ChatAttachmentMenuTest, APhoneOffersShareForEveryReceivedAttachment) {
  for (const AttachmentExitKind kind : {AttachmentExitKind::Picture, AttachmentExitKind::Video,
                                        AttachmentExitKind::AudioFile, AttachmentExitKind::File}) {
    int ran = 0;
    EXPECT_EQ(ExitItems(AttachmentLayout::Phone, true, kind, &ran), std::vector<std::string>{"share_attachment"});
    EXPECT_EQ(ran, 1) << "the item runs the share";
  }
  EXPECT_TRUE(ExitItems(AttachmentLayout::Phone, true, std::nullopt).empty()) << "a text message";
  EXPECT_TRUE(ExitItems(AttachmentLayout::Phone, true, AttachmentExitKind::Voice).empty()) << "an in-app voice message";
  std::vector<ContextMenuAction> actions;
  AppendAttachmentExitActions(actions, DecideMenuEntries(AttachmentLayout::Phone, true, AttachmentExitKind::Picture),
                              {}, {});
  ASSERT_EQ(actions.size(), 1u);
  EXPECT_EQ(actions[0].label, "分享…");
}

std::string ReadSource(const std::string& file) {
  std::ifstream in(std::string(PP_SOURCE_DIR) + "/" + file, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

// ForRequest puts the items after Copy / Edit and before Delete, from the attachment as its row was drawn.
TEST_F(ChatAttachmentMenuTest, TheMessageMenuAddsTheItemsBeforeDelete) {
  const std::string menus = ReadSource("src/present/chat/ChatMenus.cpp");
  const size_t for_request = menus.find("std::vector<ContextMenuAction> ChatMenus::ForRequest(");
  ASSERT_NE(for_request, std::string::npos);
  const size_t edit = menus.find("InsertEditAction(actions,", for_request);
  const size_t drawn = menus.find("host_.DrawnAttachmentOf(message_id)", for_request);
  const size_t exit = menus.find("AppendAttachmentExitActions(", for_request);
  const size_t remove = menus.find("\"delete_message\"", for_request);
  ASSERT_NE(exit, std::string::npos) << "the message menu no longer offers the way out";
  EXPECT_LT(edit, exit);
  EXPECT_LT(drawn, exit);
  EXPECT_LT(exit, remove);
  EXPECT_NE(menus.find("DecideMenuEntries(CurrentAttachmentLayout(), PlatformCanShareFile()", for_request),
            std::string::npos);
  EXPECT_NE(menus.find("MenuKindOf(attachment)", for_request), std::string::npos) << "nothing before it is downloaded";
  EXPECT_NE(menus.find("host_.ShareAttachment(message_id, position)", for_request), std::string::npos);
}

// "Ask AI" switches the chat's AI mode (ChatAiMode): the phone's "⋯" has it behind ThreadMenuOffersAiMode, in groups
// too; a message's own "Ask AI" (ForRequest) quotes the message and switches the mode on, in any chat with people.
TEST_F(ChatAttachmentMenuTest, TheThreadMenuAndAMessagesAskAiSwitchTheChatsAiMode) {
  const std::string menus = ReadSource("src/present/chat/ChatMenus.cpp");
  const size_t thread_menu = menus.find("void ChatMenus::OpenThreadActions(");
  ASSERT_NE(thread_menu, std::string::npos);
  const size_t gate =
      menus.find("ThreadMenuOffersAiMode(host_.AskAiCompact(), host_.AiModeOffered(), host_.AiModeOn())", thread_menu);
  const size_t item = menus.find("\"ask_ai\",", thread_menu);
  ASSERT_NE(gate, std::string::npos);
  EXPECT_LT(gate, item) << "the item is behind the rule";
  EXPECT_NE(menus.find("[this]() { host_.EnterAiMode(); }", item), std::string::npos);
  const size_t for_request = menus.find("std::vector<ContextMenuAction> ChatMenus::ForRequest(");
  ASSERT_NE(for_request, std::string::npos);
  ASSERT_LT(for_request, thread_menu);
  const std::string request = menus.substr(for_request, thread_menu - for_request);
  const size_t message_item = request.find("\"ask_ai_message\"");
  ASSERT_NE(message_item, std::string::npos);
  EXPECT_NE(request.rfind("host_.AiModeOffered()", message_item), std::string::npos) << "any chat with people";
  EXPECT_EQ(request.substr(message_item - 200, 200).find("ThreadKind::Direct"), std::string::npos)
      << "not 1:1 only any more";
  EXPECT_NE(request.find("host_.EnterAiMode();", message_item), std::string::npos);
  EXPECT_EQ(request.find("\"@ai \""), std::string::npos) << "no literal typed into the field: the mode says it";
}

} // namespace
} // namespace pbr
