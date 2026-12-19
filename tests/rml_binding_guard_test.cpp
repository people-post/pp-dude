#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

// B78: `data-rml` sets inner RML, so a bound value is parsed as markup and `{{…}}` inside it is evaluated as
// a data expression. Names, titles and message text come from other people, so plain text must be bound
// with `{{expr}}` (set as text) and `data-rml` is reserved for fields that really carry markup — by
// convention those are named `*_rml`. The markup src/ serializes (ShellHost, ContextMenuHost) is covered by
// scripts/check/check_rml_bindings.sh in CI lint, which this test mirrors for the shipped views.
namespace {

std::vector<std::filesystem::path> RmlFiles() {
  std::vector<std::filesystem::path> files;
  for (const char* dir : {"views", "samples"}) {
    const std::filesystem::path root = std::filesystem::path(PP_BROWSER_ASSETS_DIR) / dir;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
      if (entry.is_regular_file() && entry.path().extension() == ".rml") {
        files.push_back(entry.path());
      }
    }
  }
  return files;
}

std::string ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

} // namespace

TEST(RmlBindingGuardTest, DataRmlIsOnlyUsedForMarkupFields) {
  // Either quote style.
  const std::regex binding("data-rml=[\"']([^\"']*)[\"']");
  std::vector<std::string> offenders;
  size_t files = 0;
  for (const std::filesystem::path& path : RmlFiles()) {
    ++files;
    const std::string text = ReadAll(path);
    for (auto it = std::sregex_iterator(text.begin(), text.end(), binding); it != std::sregex_iterator(); ++it) {
      const std::string expr = (*it)[1];
      if (expr.size() < 4 || expr.compare(expr.size() - 4, 4, "_rml") != 0) {
        offenders.push_back(path.filename().string() + ": data-rml=\"" + expr + "\"");
      }
    }
  }
  ASSERT_GT(files, 0u) << "no .rml files under " << PP_BROWSER_ASSETS_DIR;
  EXPECT_TRUE(offenders.empty()) << "plain text must be bound as {{expr}}, not data-rml:\n"
                                 << [&] {
                                      std::string joined;
                                      for (const std::string& line : offenders) {
                                        joined += "  " + line + "\n";
                                      }
                                      return joined;
                                    }();
}

// The drawer has no "you" row any more (owner 2026-11-14); the link status is the chat list page's, bound from two
// window-model fields (ShellHost::SetChatsLink).
TEST(RmlBindingGuardTest, TheChatListLinkStatusStillResolves) {
  const std::string rml = ReadAll(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views" / "sidebar.rml");
  EXPECT_NE(rml.find("{{chats_link_text}}"), std::string::npos);
  const std::string host = ReadAll(std::filesystem::path(PP_SOURCE_DIR) / "src/view/shell/ShellHost.cpp");
  EXPECT_NE(host.find("ctor.Bind(\"chats_link_state\""), std::string::npos);
  EXPECT_NE(host.find("ctor.Bind(\"chats_link_text\""), std::string::npos);
}

// The back on New chat and Add contact is the shell's (window model): the desktop page's bar (transient_back) and the
// phone's stack bar (stack_back, StackBarLayoutTest). The pages draw no bar over it: on the phone a page's own title
// bar once took the back's taps (2026-11-07).
TEST(RmlBindingGuardTest, NewChatAndAddContactBackReachTheShellsTransientBack) {
  const std::string layout = ReadAll(std::filesystem::path(PP_SOURCE_DIR) / "src/view/shell/ShellLayoutRml.cpp");
  // The desktop's pushed page is in the detail column (ColumnPage), inside the base layer on the window model.
  const size_t base = layout.find("<div class=\\\"shell-layer shell-layer-base\\\" data-model=\\\"window\\\">");
  const size_t column = layout.find("out << ColumnPage(*top_page);");
  const size_t page = layout.find("std::string ShellLayoutRml::ColumnPage(");
  const size_t back = layout.find("data-event-click=\\\"transient_back()\\\"", page);
  ASSERT_NE(base, std::string::npos);
  ASSERT_NE(column, std::string::npos);
  ASSERT_NE(back, std::string::npos);
  EXPECT_LT(base, column) << "the column page is drawn in the window-model layer";
  const std::string host = ReadAll(std::filesystem::path(PP_SOURCE_DIR) / "src/view/shell/ShellHost.cpp");
  const size_t window_model = host.find("Register(context, \"window\"");
  const size_t event = host.find("BindEventCallback(\"transient_back\"");
  ASSERT_NE(event, std::string::npos);
  EXPECT_LT(window_model, event);
  for (const char* view : {"new_chat.rml", "add_contact.rml"}) {
    const std::string rml = ReadAll(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views" / view);
    EXPECT_EQ(rml.find("pane-nav"), std::string::npos) << view << ": no bar of its own";
  }
}

// Kenneth 2026-11-07: the AI drawer's last row was hidden behind a bottom bar (the engine leaves a scroller's bottom
// padding out of its scroll height): an end spacer, sized by ShellHost for the home indicator. The list
// draws 20 conversations and 20 more near its end (SessionListWindow, like the chats list).
TEST(RmlBindingGuardTest, TheAiDrawerListEndsWithASpacerAndGrowsOnScroll) {
  const std::string rml = ReadAll(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views" / "ai_drawer.rml");
  const size_t list = rml.find("id=\"ai-drawer-sessions\"");
  const size_t rows = rml.find("data-for=\"session : ai_sessions\"");
  const size_t spacer = rml.find("id=\"ai-drawer-list-end\"");
  ASSERT_NE(list, std::string::npos);
  ASSERT_NE(spacer, std::string::npos);
  EXPECT_LT(rows, spacer);
  EXPECT_EQ(rml.find("ai-drawer-me"), std::string::npos) << "no \"you\" bar: the spacer only clears the home indicator";
  EXPECT_NE(rml.substr(list, rml.find('>', list) - list).find("data-event-scroll=\"ai_sessions_scroll()\""),
            std::string::npos);
  const std::string host = ReadAll(std::filesystem::path(PP_SOURCE_DIR) / "src/view/shell/ShellHost.cpp");
  EXPECT_NE(host.find("GetElementById(\"ai-drawer-list-end\"), \"height\""), std::string::npos);
  const std::string controller = ReadAll(std::filesystem::path(PP_SOURCE_DIR) / "src/present/chat/ChatController.cpp");
  EXPECT_NE(controller.find("a.ai_sessions_scroll = "), std::string::npos);
}

// Kenneth 2026-11-07: an AI conversation's header showed a fixed star; it shows its list row's letter and colour.
TEST(RmlBindingGuardTest, TheChatHeaderShowsTheRowsGlyphForAnAiConversation) {
  // The phone's header is in its stack bar (projects/nav-stacks § 3).
  const std::string rml = ReadAll(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views" / "chat_bar.rml");
  const size_t start = rml.find("<div class=\"chat-header-avatar\"");
  ASSERT_NE(start, std::string::npos);
  const std::string avatar = rml.substr(start, rml.find("<div class=\"chat-header-text\">", start) - start);
  EXPECT_EQ(avatar.find("sparkle"), std::string::npos);
  EXPECT_EQ(avatar.find("!thread_is_ai && !thread_is_group && thread_avatar_tone"), std::string::npos);
  EXPECT_NE(avatar.find("data-if=\"!thread_is_group && !thread_has_icon\">{{thread_avatar_letter}}"),
            std::string::npos);
  const std::string chrome = ReadAll(std::filesystem::path(PP_SOURCE_DIR) / "src/present/chat/ChatThreadChrome.cpp");
  EXPECT_NE(chrome.find("MakeAvatarGlyph(label.title, label.stable_id)"), std::string::npos)
      << "the row's own inputs (ChatPresenter)";
}
