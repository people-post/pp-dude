// pp_dude_page_shot: one page of the app drawn by the real renderer (the desktop GL backend), with the app's fonts,
// stylesheets and theme, as a pushed page on a phone or in a split's detail column, so a change to how a page looks can
// be seen without a device.
// scripts/dev/page_shot.sh runs it on a virtual display and saves the window as a PNG; it is never run by ctest.
//
//   pp_dude_page_shot [--width-dp N] [--height-dp N] [--ratio N] [--theme light|dark] [--language en|zh-Hans]
//                     [--layout stacked|split] [--scroll-to SELECTOR] [--select SELECTOR FROM TO [--menu]] PAGE ARGS...
//
// The window ("pp-page-shot") is drawn a few frames, then "ready" is printed and it stays drawn until stdin closes.
// Pages: `document` (DocumentPages, as the app opens its own file: Text, Markdown, HTML or PDF by its name), and
// `attachment` (the same file as a chat's attachment opens: read first, with "Open in another app" and what an
// attachment's page says), `settings_section ID` (a Settings section, e.g. profile, with placeholder values) and
// `group_info` (a group's page with a few members), `new_group` (a new group's pick, two of three people ticked) and
// `new_group_name` (the page naming it), `chat_ai_mode LEVEL [DRAFT]` (a chat in its AI mode: me, answer, all, or
// off), `chat_fold` (a chat whose long messages fold behind Show more), `chat_files` (a chat with files, card
// files among them), `chat_reactions` (messages with a few reactions and with many), `contact_detail` (a person's
// page), `node_add_ask` (Add a node… asking whether the node is the person's own) and `node_page_ask`
// (an own node's page with that question above its tools). Another page is one more branch of Scene below.
//
// `--layout split` draws the page in a split's detail column beside a 64dp rail (a tablet), as a list's pick for a
// Settings section and pushed with its back for the others; the default is the phone's window under its stack bar.
// `--select SELECTOR FROM TO` focuses that text area and selects characters FROM to TO (equal: a caret there);
// `--menu` then opens its text menu as a long press on it does.
#include "i18n/LocalizationService.h"
#include "platform/IAssetLocator.h"
#include "platform/ui/RmlUi_Backend.h"
#include "present/document/Document.h"
#include "present/document/DocumentPages.h"
#include "config/SessionStore.h"
#include "core/directory/DirectoryWords.h"
#include "present/CardFileNote.h"
#include "present/chat/ChatAiMode.h"
#include "present/chat/GroupInfoPage.h"
#include "present/contacts/ContactsController.h"
#include "present/contacts/PeoplePickerController.h"
#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsController.h"
#include "present/settings/SettingsHost.h"
#include "present/shell/DeferredStartup.h"
#include "view/ContextMenuHost.h"
#include "view/ViewCatalog.h"
#include "view/ViewSystem.h"
#include "view/chat/AssistantBubble.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/chat/TranscriptMarkup.h"
#include "view/nodes/NodeModels.h"
#include "view/shell/DataModelHost.h"

#include <SDL3/SDL.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/widgets/ElementFormControlTextArea.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace pp::dude::present {
/** The picker's ticks and Next, as a tap gives them (its test's access, for the shot's scenes). */
class PeoplePickerControllerTestAccess {
public:
  static void Tap(PeoplePickerController& picker, const std::string& id) { picker.OnToggleContact(id); }
  static void Confirm(PeoplePickerController& picker) { picker.OnConfirm(); }
};
} // namespace pp::dude::present

namespace {

using namespace pp::dude;

constexpr const char* kTitle = "pp-page-shot";

class SourceAssets : public platform::IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).lexically_normal().string();
  }
};

std::string ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string Asset(const std::string& relative) {
  return ReadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative);
}

struct Options {
  int width_dp = 390;
  int height_dp = 844;
  float ratio = 2;
  std::string theme = "light";
  std::string language = "en";
  std::string scroll_to;
  std::string select_in;
  int select_from = 0;
  int select_to = 0;
  bool menu = false;
  bool split = false;
  std::vector<std::string> scene;
};

bool ParseOptions(const int argc, char** argv, Options& out) {
  for (int k = 1; k < argc; ++k) {
    const std::string arg = argv[k];
    const bool has_value = k + 1 < argc;
    if (arg == "--width-dp" && has_value) {
      out.width_dp = std::atoi(argv[++k]);
    } else if (arg == "--height-dp" && has_value) {
      out.height_dp = std::atoi(argv[++k]);
    } else if (arg == "--ratio" && has_value) {
      out.ratio = static_cast<float>(std::atof(argv[++k]));
    } else if (arg == "--theme" && has_value) {
      out.theme = argv[++k];
    } else if (arg == "--language" && has_value) {
      out.language = argv[++k];
    } else if (arg == "--layout" && has_value) {
      const std::string layout = argv[++k];
      if (layout != "stacked" && layout != "split") {
        return false;
      }
      out.split = layout == "split";
    } else if (arg == "--scroll-to" && has_value) {
      out.scroll_to = argv[++k];
    } else if (arg == "--select" && k + 3 < argc) {
      out.select_in = argv[++k];
      out.select_from = std::atoi(argv[++k]);
      out.select_to = std::atoi(argv[++k]);
    } else if (arg == "--menu") {
      out.menu = true;
    } else {
      out.scene.push_back(arg);
    }
  }
  return out.width_dp > 0 && out.height_dp > 0 && out.ratio > 0 && (out.theme == "light" || out.theme == "dark") &&
         !out.scene.empty();
}

/** The app's fonts, as Application and DeferredStartup load them. */
void LoadAppFonts() {
  const std::string fonts = std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/";
  ui::LoadFontFace(fonts + "LatoLatin-Regular.ttf");
  for (const char* file : {"Inter-Regular.ttf", "Inter-Medium.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf"}) {
    ui::LoadFontFace(fonts + file);
  }
  present::LoadChineseFonts();
  // The emoji, as DeferredStartup adds them: fallback faces, the colour one first.
  for (const char* file : {"NotoColorEmoji.ttf", "NotoEmoji-Regular.ttf"}) {
    ui::LoadFontFace(fonts + file, /*fallback_face=*/true);
  }
}

/** The phone's stack bar over a pushed page (ShellLayoutRml::StackBar): its back and `title`; none when empty. */
std::string StackBarRml(const std::string& title) {
  if (title.empty()) {
    return {};
  }
  return "<div class=\"shell-stack-bar-host shell-layer-compact\" id=\"shell-stack-bar-host\"><div "
         "class=\"shell-stack-bar\" id=\"shell-stack-bar\"><div class=\"bar-material\"></div><div "
         "class=\"bar-fade\"></div><button class=\"shell-stack-back shell-circle-btn\" id=\"shell-stack-back\" "
         "type=\"button\"><span class=\"shell-circle-btn-face\"><svg src=\"../icons/v2/back.svg\"></svg></span>"
         "</button><p class=\"shell-stack-title\" id=\"shell-stack-title\">" +
         title + "</p></div></div>";
}

/**
 * A page's view as a pushed page, with the app's stylesheets in `theme`: the frames ShellLayoutRml makes (TransientPage
 * on a phone; ColumnPage in a split, beside the rail and the list), with the window's touch class. `picked`: a list's
 * pick in a split (no back). `stack_title`: on a phone, the stack bar over it with that title.
 */
std::string PageRml(const std::string& view_key, const Options& options, const bool picked,
                    const std::string& stack_title) {
  const std::string size =
      "width: " + std::to_string(options.width_dp) + "dp; height: " + std::to_string(options.height_dp) + "dp;";
  const std::string head = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                           Asset("themes/rail.rcss") + Asset("themes/colors-" + options.theme + ".rcss") +
                           "</style></head>";
  const std::string body = view::ViewCatalog::LoadBody(view_key);
  if (!options.split) {
    return head +
           "<body class=\"shell-body shell-body--capsule\" style=\"padding: 0; font-family: LatoLatin; "
           "font-size: 15dp;\"><div class=\"shell-columns column--narrow input--touch\" id=\"shell-columns\" "
           "style=\"" +
           size +
           "\"><div class=\"shell-layer shell-layer-transient shell-layer-compact\" style=\"position: absolute; "
           "top: 0; left: 0; " +
           size + "\"><div class=\"shell-pane shell-pane-transient shell-page\" style=\"" + size + "\">" + body +
           "</div></div>" + StackBarRml(stack_title) + "</div></body></rml>";
  }
  const std::string back = picked ? std::string()
                                  : "<div class=\"shell-transient-chrome surface-chrome\"><button "
                                    "class=\"shell-back-btn\" type=\"button\"><svg src=\"../icons/v2/back.svg\">"
                                    "</svg></button></div>";
  return head +
         "<body class=\"shell-body shell-body--rail\" style=\"padding: 0; font-family: LatoLatin; font-size: 15dp;\">"
         "<div class=\"shell-columns column--wide input--touch\" id=\"shell-columns\" style=\"" +
         size +
         "\"><div class=\"shell-layer shell-layer-base\"><div class=\"shell-pane-row\">"
         "<div class=\"shell-nav-rail\" id=\"shell-nav-rail-mount\"></div>"
         "<div class=\"shell-pane shell-pane-secondary column--list\" style=\"flex: 0 1 320dp;\"></div>"
         "<div class=\"shell-pane shell-pane-primary shell-column-page" +
         (picked ? "" : " shell-column-page--back") + "\" id=\"shell-column-page\">" + back +
         "<div class=\"shell-pane " + (picked ? "shell-pane-picked" : "shell-pane-transient") +
         " shell-page\"><div class=\"shell-pane-body\">" + body + "</div></div></div></div></div></div></body></rml>";
}

/**
 * A chat as the shell frames it, with the app's stylesheets in `theme`: on a phone the chat over Chats (the stack bar
 * with chat_bar.rml, the transcript, the composer's bar); in a split, the conversation's column beside the rail and the
 * list (its header strip in chat.rml, the floating composer). As ShellLayoutRml's CompactBase / ExpandedBase make them.
 */
std::string ChatRml(const Options& options) {
  const std::string size =
      "width: " + std::to_string(options.width_dp) + "dp; height: " + std::to_string(options.height_dp) + "dp;";
  const std::string head = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                           Asset("themes/rail.rcss") + Asset("themes/colors-" + options.theme + ".rcss") +
                           "</style></head>";
  const std::string chat = view::ViewCatalog::LoadBody("chat");
  const std::string composer = view::ViewCatalog::LoadBody("composer");
  const std::string bar = view::ViewCatalog::LoadBody("chat_bar");
  if (!options.split) {
    return head +
           "<body class=\"shell-body shell-body--capsule\" style=\"padding: 0; font-family: LatoLatin; "
           "font-size: 15dp;\"><div class=\"shell-columns column--narrow input--touch\" id=\"shell-columns\" "
           "style=\"" +
           size +
           "\"><div class=\"shell-layer shell-layer-base shell-layer-compact\" id=\"shell-base-layer\">"
           "<div class=\"shell-chat-overlay\" id=\"shell-chat-overlay\"><div class=\"shell-pane-body\" "
           "id=\"pane-body-chat\">" +
           chat +
           "</div><div class=\"shell-composer-bar\"><div class=\"shell-composer-mount surface-chrome\" "
           "id=\"shell-composer-mount\">" +
           composer +
           "</div></div></div></div><div class=\"shell-stack-bar-host shell-layer-compact\" "
           "id=\"shell-stack-bar-host\"><div class=\"shell-stack-bar\" id=\"shell-stack-bar\">"
           "<div class=\"bar-material\"></div><div class=\"bar-fade\"></div>"
           "<div class=\"shell-stack-block\" id=\"shell-stack-block\">" +
           bar +
           "</div><button class=\"shell-stack-back shell-circle-btn\" id=\"shell-stack-back\" type=\"button\">"
           "<span class=\"shell-circle-btn-face\"><svg src=\"../icons/v2/back.svg\"></svg></span></button>"
           "</div></div></div></body></rml>";
  }
  std::string split_chat = chat;
  const std::string mount = "id=\"pane-bar-chat\">";
  if (const size_t at = split_chat.find(mount); at != std::string::npos) {
    split_chat.insert(at + mount.size(), bar);
  }
  return head +
         "<body class=\"shell-body shell-body--rail\" style=\"padding: 0; font-family: LatoLatin; font-size: 15dp;\">"
         "<div class=\"shell-columns column--wide input--touch\" id=\"shell-columns\" style=\"" +
         size +
         "\"><div class=\"shell-layer shell-layer-base\"><div class=\"shell-pane-row\">"
         "<div class=\"shell-nav-rail\" id=\"shell-nav-rail-mount\"></div>"
         "<div class=\"shell-pane shell-pane-secondary column--list\" style=\"flex: 0 1 320dp;\"></div>"
         "<div class=\"shell-pane shell-pane-chat shell-pane-primary\" id=\"pane-chat\"><div class=\"shell-pane-body\" "
         "id=\"pane-body-chat\">" +
         split_chat +
         "</div><div class=\"shell-pane-composer-bar\"><div class=\"bar-material\"></div>"
         "<div class=\"shell-pane-composer\" id=\"pane-composer-chat\">" +
         composer + "</div></div></div></div></div></div></body></rml>";
}

/** A transcript row as ChatController's rows give it: its class, its bubble, the end of its run. */
view::MessageDisplayRow ChatRow(const std::string& id, const char* row_class, std::string content, const bool ours,
                                const bool run_end) {
  view::MessageDisplayRow row;
  row.message_id = id.c_str();
  row.row_class = row_class;
  if (run_end) {
    (void)view::AddBubbleTail(content, ours);
  }
  row.content_rml = content.c_str();
  row.run_end = run_end;
  row.time_label = "18:32";
  return row;
}

std::string TextBubble(const std::string& id, const bool ours, const std::string& text) {
  view::TranscriptTextBubble bubble;
  bubble.message_id = id;
  bubble.id_arg = id;
  bubble.ours = ours;
  bubble.text = text;
  bubble.clock = "18:32";
  return view::TranscriptBodyRml(bubble);
}

/**
 * `chat_ai_mode LEVEL [DRAFT]`: a chat with Ada in its AI mode at LEVEL (me, answer, all; `off`: the chat as it is
 * without it), DRAFT typed in the field. The transcript has an answer only this device has ("Only you") and a shared
 * one ("Shared").
 */
void FillAiModeChat(view::ChatScreenState& chat, const std::string& level, const std::string& draft) {
  chat.thread_title = "Ada";
  chat.thread_subtitle = "";
  chat.thread_avatar_letter = "A";
  chat.thread_avatar_tone = 2;
  chat.thread_is_private = true;
  chat.use_messages_layout = true;
  chat.show_voice = true;
  chat.show_capture = true;
  chat.show_attach_button = true;
  chat.show_ai_mode_button = true;
  chat.draft = draft.c_str();
  const bool on = level != "off";
  chat.ai_mode = on;
  chat.ai_mode_level = on ? level.c_str() : "me";
  const present::AiModeLevel mode = present::AiModeLevelOfWord(level);
  chat.ai_mode_note =
      on ? view::ViewText(std::string("chat.ai_mode.note.") + present::AiModeLevelWord(mode)).c_str() : "";
  std::string private_answer = view::AssistantBubbleRml(
      std::nullopt,
      "<p>Saturday at Tahoe: sunny, 14 °C at the trailhead, light wind after noon. Bring a layer for "
      "the summit.</p>");
  view::AddOnlyYouMark(private_answer);
  view::TranscriptTextBubble shared;
  shared.message_id = shared.id_arg = "m6";
  shared.shared_badge = true;
  shared.text = "The Rubicon trail is 8 km with 300 m of climb: about three hours with stops.";
  shared.clock = "18:35";
  chat.messages = {
      ChatRow("m1", "message-row-peer", TextBubble("m1", false, "Still on for the hike on Saturday?"), false, true),
      ChatRow("m2", "message-row-user", TextBubble("m2", true, "Yes! Rubicon or Eagle Lake?"), true, false),
      ChatRow("m3", "message-row-user", TextBubble("m3", true, "@ai what's the weather at Tahoe on Saturday?"), true,
              true),
      ChatRow("m4", "message-row-ai", private_answer, false, true),
      ChatRow("m5", "message-row-peer", TextBubble("m5", false, "How long is Rubicon?"), false, true),
      ChatRow("m6", "message-row-ai", view::TranscriptBodyRml(shared), false, true),
  };
}

/**
 * `chat_fold`: a chat with Ada where a long message folds (Show more) and one of ours is shown whole (Show less), as a
 * chat with people draws them (TranscriptTextBubble::folds).
 */
void FillFoldChat(view::ChatScreenState& chat) {
  FillAiModeChat(chat, "off", "");
  auto long_bubble = [](const std::string& id, const bool ours, const std::string& text, const bool expanded) {
    view::TranscriptTextBubble bubble;
    bubble.message_id = bubble.id_arg = id;
    bubble.ours = ours;
    bubble.text = text;
    bubble.clock = "18:40";
    bubble.folds = true;
    bubble.expanded = expanded;
    return view::TranscriptBodyRml(bubble);
  };
  const std::string notes =
      "Here is the plan for Saturday, so nobody has to scroll back for it.\n\n"
      "We meet at the Eagle Falls trailhead at 7:30. Parking fills up early, so please share rides if you can; "
      "I can take three people from the station.\n\n"
      "The trail: Rubicon from Eagle Falls to D. L. Bliss, about 8 km one way with 300 m of climb. We walk at the "
      "pace of the slowest, with a long stop at the lighthouse and lunch at Emerald Point.\n\n"
      "Bring: water (two litres), lunch, a warm layer, sun cream, and shoes you have walked in before. The path is "
      "rocky near the lake.\n\n"
      "If it rains we move to Sunday; I will write here by Friday 18:00 either way.";
  const std::string list =
      "Packing list:\n1. Water\n2. Lunch\n3. Warm layer\n4. Sun cream\n5. Hat\n6. First aid kit\n7. Map\n"
      "8. Phone and power bank\n9. Cash for parking\n10. Swimsuit\n11. Towel\n12. Snacks\n13. Camera";
  chat.messages = {
      ChatRow("m1", "message-row-peer", TextBubble("m1", false, "Still on for the hike on Saturday?"), false, true),
      ChatRow("m2", "message-row-user", long_bubble("m2", true, notes, false), true, true),
      ChatRow("m3", "message-row-peer", long_bubble("m3", false, list, false), false, true),
      ChatRow("m4", "message-row-user", long_bubble("m4", true, list, true), true, true),
  };
}

/**
 * `chat_files`: a chat with Ada with files in it: a PDF, her account card file (drawn like a contact card), our
 * key-only card file, one of hers not downloaded yet, and one that could not be read (a plain file card).
 */
void FillFilesChat(view::ChatScreenState& chat) {
  FillAiModeChat(chat, "off", "");
  auto file = [](const std::string& id, const std::string& name, const std::string& size) {
    view::TranscriptFileCard card;
    card.message_id = id;
    card.label = name;
    card.size_text = size;
    card.time.clock = "18:40";
    return view::TranscriptBodyRml(view::TranscriptBody{card});
  };
  view::TranscriptWaitingCard waiting;
  waiting.message_id = "m5";
  waiting.label = "Grace.ppcard";
  waiting.size_text = "1.1 KB";
  // The two read card files as the presenter draws them (CardFileFace), from what a card's read gives.
  auto entry = [](const std::string& type, const std::string& fingerprint, const std::string& role) {
    pp::core::CardEntryView e;
    e.type = type;
    e.status = pp::core::CardEntryStatus::Verified;
    e.fingerprint = fingerprint;
    e.role = role;
    e.account_id = type == "messaging" ? "ada-account" : "";
    return e;
  };
  pp::core::CardView ada{.name = "Ada", .entries = {entry("messaging", "9f8e-7d6c-5b4a-3928", "")}};
  ada.verified_name = "Ada";
  view::TranscriptCardFile account = present::CardFileFace(ada).value();
  account.message_id = "m2";
  account.time.clock = "18:40";
  const pp::core::CardView robin{
      .name = "Robin",
      .entries = {entry("ledger-key", "1a2b-3c4d-5e6f-7a8b", "owner"),
                  entry("ledger-key", "2b3c-4d5e-6f7a-8b9c", "fee"), entry("relay-host", "3c4d-5e6f-7a8b-9c0d", "")}};
  view::TranscriptCardFile keys = present::CardFileFace(robin).value();
  keys.message_id = "m3";
  keys.time.clock = "18:41";
  chat.messages = {
      ChatRow("m1", "message-row-peer", file("m1", "Trail map.pdf", "2.4 MB"), false, true),
      ChatRow("m2", "message-row-peer", view::TranscriptBodyRml(view::TranscriptBody{account}), false, true),
      ChatRow("m3", "message-row-user", view::TranscriptBodyRml(view::TranscriptBody{keys}), true, true),
      ChatRow("m4", "message-row-peer", TextBubble("m4", false, "And here is Grace's card:"), false, true),
      ChatRow("m5", "message-row-peer", view::TranscriptBodyRml(view::TranscriptBody{waiting}), false, true),
      ChatRow("m6", "message-row-peer", file("m6", "Old.ppcard", "1.3 KB"), false, true),
  };
}

/**
 * `chat_reactions`: a chat with Ada where messages carry reactions: a few on a short bubble, many on a long one and on
 * one of ours (more than fit on one line), a few on a short one of ours, as DressTranscriptRow hangs them.
 */
void FillReactionsChat(view::ChatScreenState& chat) {
  FillAiModeChat(chat, "off", "");
  // The bar's second line: the link path, as a 1:1 chat with a direct link has it.
  chat.show_peer_link = true;
  chat.peer_link_direct = true;
  chat.peer_link_status = view::ViewText("chat.link.direct").c_str();
  auto dressed = [](const std::string& id, const bool ours, const std::string& text,
                    const std::vector<view::TranscriptReactionChip>& chips) {
    std::string content = TextBubble(id, ours, text);
    view::TranscriptRowDress dress;
    dress.message_id = id;
    dress.reactions = chips;
    view::DressTranscriptRow(content, dress);
    view::MessageDisplayRow row = ChatRow(id, ours ? "message-row-user" : "message-row-peer", content, ours, true);
    row.has_reactions = true;
    row.reaction_lines = static_cast<int>(view::ReactionLineCount(chips.size()));
    return row;
  };
  const std::vector<view::TranscriptReactionChip> few = {{"👍", 2, true}, {"❤️", 1, false}};
  const std::vector<view::TranscriptReactionChip> many = {
      {"👍", 3, true},  {"❤️", 2, false},  {"😂", 1, false}, {"😮", 1, false}, {"😢", 1, false}, {"🙏", 4, false},
      {"🔥", 1, false}, {"🎉", 2, false}, {"👏", 1, false}, {"💯", 1, false}, {"🤔", 1, false}, {"😍", 1, false}};
  const std::vector<view::TranscriptReactionChip> some = {{"🎉", 1, false}, {"🙌", 1, false}, {"😄", 1, false},
                                                          {"👍", 2, false}, {"❤️", 1, true},   {"🔥", 1, false},
                                                          {"😮", 1, false}};
  chat.messages = {
      dressed("m1", false, "Still on for the hike on Saturday?", few),
      dressed("m2", false,
              "We meet at the Eagle Falls trailhead at 7:30. Parking fills up early, so please share rides.", many),
      dressed("m3", true, "Great, see you all there!", some),
      dressed("m4", true, "Ok!", few),
      ChatRow("m5", "message-row-peer", TextBubble("m5", false, "Bring a warm layer."), false, true),
  };
}

/** A group with a few members, for `group_info`. */
class ShotGroupHost : public present::GroupInfoPageHost {
public:
  present::GroupInfoScreen GroupInfoRead(const std::string& thread_id) override {
    present::GroupInfoScreen screen;
    screen.thread_id = thread_id;
    screen.group_id = "group-1";
    screen.title = "Weekend hikes";
    screen.member_count = 4;
    for (const char* name : {"Ada", "Grace", "Linus", "Me"}) {
      present::GroupMemberRow row;
      row.identity = std::string("id-") + name;
      row.title = name;
      row.is_owner = std::string(name) == "Ada";
      screen.preview.push_back(row);
    }
    screen.show_members = screen.show_calls = screen.show_rename = screen.show_leave = true;
    screen.show_preset = true;
    return screen;
  }
  int GroupInfoPushPage(const view::PaneSpec&) override { return 1; }
  void GroupInfoClosePage(int) override {}
  bool GroupInfoPageOpen(int) const override { return true; }
  bool GroupInfoPageShown(int) const override { return true; }
  void GroupInfoCall(const std::string&, bool) override {}
  void GroupInfoMute(const std::string&, bool) override {}
  void GroupInfoRename(const std::string&, bool) override {}
  void GroupInfoRestoreName(const std::string&) override {}
  void GroupInfoViewAll(const std::string&) override {}
  void GroupInfoAddMember(const std::string&) override {}
  void GroupInfoChoosePreset(const std::string&, present::GroupPreset) override {}
  void GroupInfoTapMember(const std::string&, const std::string&) override {}
  void GroupInfoLeave(const std::string&) override {}
  void GroupInfoDissolve(const std::string&) override {}
  void GroupInfoInviteLink(const std::string&) override {}
  void GroupInfoRevokeLink(const std::string&, const std::string&) override {}
};

/** What a page needs alive while it is drawn. */
struct Scene {
  std::unique_ptr<present::DocumentPages> document_pages;
  config::SessionStore store;
  std::unique_ptr<present::SettingsController> settings;
  ShotGroupHost group_host;
  std::unique_ptr<present::GroupInfoPage> group_info;
  std::unique_ptr<present::PeoplePickerController> picker;
  std::unique_ptr<present::ContactsController> contacts;
  /** `node_add_ask`, `node_page_ask`: the node pages' models, bound into the "settings" model as the app does. */
  std::unique_ptr<view::NodeModels> nodes;
  /** `chat_ai_mode`: the chat's state, on the "chat" model; the page is the chat's frame (ChatRml). */
  view::ChatScreenState chat;
  bool chat_page = false;
  /** A list's pick in a split (a Settings section), not a page pushed over one. */
  bool picked = false;
  /** Filled into the loaded page: a Settings section's rows into its mount. */
  std::string section_key;
  std::string section_title;
  /** On a phone, the stack bar's title over the page (none: no bar is drawn). */
  std::string stack_title;
};

/** Fills the page's model for `options.scene` and returns its view key; empty when the scene is unknown. */
std::string StartScene(ui::Context* context, const Options& options, Scene& scene) {
  const std::vector<std::string>& args = options.scene;
  if ((args[0] == "document" || args[0] == "attachment") && args.size() == 2) {
    scene.document_pages = std::make_unique<present::DocumentPages>();
    scene.document_pages->RegisterModel(context);
    view::ShellNavigationPorts shell;
    shell.push_page = [](const view::PaneSpec&) { return 1; };
    scene.document_pages->BindShellNavigation(shell);
    present::Document document;
    document.title = std::filesystem::path(args[1]).filename().string();
    document.format = present::DocumentFormatOfName(document.title);
    document.bytes = ReadFile(args[1]);
    if (args[0] == "attachment") {
      present::ReadDocument read = present::ReadDocumentOf(document.title, document.format, document.bytes);
      read.source = present::DocumentSource{"thread", "message"};
      scene.document_pages->OpenRead(read);
    } else {
      scene.document_pages->Open(document);
    }
    return present::DocumentPages::kKey;
  }
  if (args[0] == "settings_section" && args.size() == 2) {
    scene.settings = std::make_unique<present::SettingsController>();
    present::SettingsCommands commands;
    commands.session_store = [&scene]() -> config::SessionStore& { return scene.store; };
    commands.load_profile_identity = []() {
      pp::core::ProfileIdentityView view;
      view.ready = true;
      view.nickname = "Robin";
      return view;
    };
    scene.settings->BindCommands(commands);
    present::SettingsHost& host = *scene.settings;
    present::SettingsUiState& state = host.UiState();
    state.profile_nickname = "Robin";
    state.profile_account_id = "account:7Q2LMX4KD9PVR3ZTN8WB5HCY6FJ";
    state.profile_avatar_letter = "R";
    host.PushToView(true);
    if (!scene.settings->RegisterModel(context)) {
      return {};
    }
    scene.picked = true;
    scene.section_key = "settings_section_" + args[1];
    scene.section_title = i18n::LocalizationService::Instance().Tr("settings." + args[1] + ".title");
    return "settings_section";
  }
  if ((args[0] == "new_group" || args[0] == "new_group_name") && args.size() == 1) {
    using pbr::Contact, pbr::MessagingContactsPorts, pbr::MessagingView, pbr::Roe;
    scene.picker = std::make_unique<present::PeoplePickerController>();
    std::vector<Contact> people;
    for (const char* name : {"Ada", "Grace", "Linus"}) {
      Contact contact;
      contact.id = std::string("c-") + name;
      contact.display_name = name;
      contact.ids.push_back(pp::core::ContactId{pp::core::ContactIdKind::Account, std::string("acct-") + name, true});
      people.push_back(contact);
    }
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
    scene.picker->BindContactsPorts(contacts);
    present::UnlockEnsurePorts unlock;
    unlock.ensure_unlocked = [](std::function<void(bool)> done) { done(true); };
    scene.picker->BindUnlockEnsure(unlock);
    view::ShellNavigationPorts shell;
    shell.push_page = [](const view::PaneSpec&) { return 1; };
    scene.picker->BindShellNavigation(shell);
    if (!scene.picker->RegisterModel(context)) {
      return {};
    }
    scene.picker->OpenFree();
    present::PeoplePickerControllerTestAccess::Tap(*scene.picker, "c-Ada");
    present::PeoplePickerControllerTestAccess::Tap(*scene.picker, "c-Grace");
    if (args[0] == "new_group") {
      return "people_picker";
    }
    present::PeoplePickerControllerTestAccess::Confirm(*scene.picker);
    return present::PeoplePickerController::kNamePageKey;
  }
  if ((args[0] == "chat_ai_mode" && (args.size() == 2 || args.size() == 3)) ||
      ((args[0] == "chat_fold" || args[0] == "chat_files" || args[0] == "chat_reactions") && args.size() == 1)) {
    if (args[0] == "chat_fold") {
      FillFoldChat(scene.chat);
    } else if (args[0] == "chat_reactions") {
      FillReactionsChat(scene.chat);
    } else if (args[0] == "chat_files") {
      FillFilesChat(scene.chat);
    } else {
      FillAiModeChat(scene.chat, args[1], args.size() == 3 ? args[2] : "");
    }
    if (!view::DataModelHost::Instance().Register(context, "chat", [&scene](ui::DataModelConstructor& ctor) {
          view::BindChatScreenState(ctor, scene.chat);
        })) {
      return {};
    }
    scene.chat_page = true;
    return "chat";
  }
  if ((args[0] == "node_add_ask" || args[0] == "node_page_ask") && args.size() == 1) {
    scene.settings = std::make_unique<present::SettingsController>();
    scene.nodes = std::make_unique<view::NodeModels>(view::NodeModels{
        .nodes = view::NodesModel({}),
        .page = view::NodePageModel({}),
        .add = view::NodeAddModel({}),
        .price = view::NodePriceModel({}),
        .pay = view::PayPageModel({}),
        .end = view::NodeEndModel({}),
        .share = view::NodeShareModel({}),
    });
    if (!scene.settings->RegisterModel(
            context, [&scene, context](ui::DataModelConstructor& ctor) { scene.nodes->Bind(ctor, context); })) {
      return {};
    }
    if (args[0] == "node_add_ask") {
      scene.nodes->add.Show({.stage = view::NodeAddStage::AskOwner, .draft = "pp-node://3k9wq…"});
      return "node_add";
    }
    view::NodePageShown page;
    page.role = view::NodeRole::Owner;
    page.head = {.key = "n1",
                 .title = "home.example.org",
                 .line = "Working",
                 .tone = view::StatusTone::Ok,
                 .face = {.letter = "H", .tone = 3, .node_glyph = true}};
    page.terms = {.price = "Free", .mailbox = "1 GB", .store = "5 GB", .grace = "7 days"};
    page.status = {{.line = "Reachable from the internet", .tone = view::StatusTone::Ok}};
    page.can_invite = page.can_price = page.can_share = page.can_end = page.can_remove = true;
    page.ask_owner = true;
    scene.nodes->page.Show(std::move(page));
    return "node_page";
  }
  if (args[0] == "contact_detail" && args.size() == 1) {
    using pbr::Contact, pbr::MessagingContactsPorts, pbr::MessagingView, pbr::Roe;
    Contact ada;
    ada.id = "c-Ada";
    ada.display_name = "Ada Lovelace";
    ada.local.display_name = ada.display_name;
    ada.trust = pp::core::TrustLevel::Friendly;
    ada.ids.push_back(pp::core::ContactId{pp::core::ContactIdKind::Account, "account:9F8E7D6C5B4A3928QWERTYZX", true});
    MessagingContactsPorts ports;
    ports.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      return view;
    };
    ports.list_contacts = [ada]() { return Roe<std::vector<Contact>>(std::vector<Contact>{ada}); };
    ports.get_contact = [ada](const std::string& id) {
      return Roe<std::optional<Contact>>(id == ada.id ? std::optional<Contact>(ada) : std::optional<Contact>());
    };
    scene.contacts = std::make_unique<present::ContactsController>();
    scene.contacts->BindContactsPorts(ports);
    if (!scene.contacts->RegisterModel(context)) {
      return {};
    }
    scene.contacts->OnSelectContact(ada.id);
    scene.stack_title = scene.contacts->Selected().title.c_str();
    return "contact_detail";
  }
  if (args[0] == "group_info" && args.size() == 1) {
    scene.group_info = std::make_unique<present::GroupInfoPage>(scene.group_host);
    if (!scene.group_info->Register(context) || !scene.group_info->Open("thread-1")) {
      return {};
    }
    return "group_info";
  }
  return {};
}

/** What the scene fills into the page once it is loaded. */
void FinishScene(ui::ElementDocument* document, const Scene& scene) {
  if (scene.section_key.empty()) {
    return;
  }
  if (ui::Element* mount = document->GetElementById("settings-section-mount")) {
    mount->SetInnerRML(view::ViewCatalog::LoadBody(scene.section_key));
  }
  if (ui::Element* title = document->QuerySelector(".settings-header-title")) {
    title->SetInnerRML(scene.section_title);
  }
}

} // namespace

int main(int argc, char** argv) {
  Options options;
  if (!ParseOptions(argc, argv, options)) {
    std::cerr
        << "usage: pp_dude_page_shot [--width-dp N] [--height-dp N] [--ratio N] [--theme light|dark] "
           "[--language en|zh-Hans] [--layout stacked|split] [--scroll-to SELECTOR] [--select SELECTOR FROM TO "
           "[--menu]] "
           "document|attachment FILE | "
           "settings_section ID | group_info | new_group | new_group_name | chat_ai_mode me|answer|all|off [DRAFT] | "
           "chat_fold | chat_files | node_add_ask | node_page_ask\n";
    return 2;
  }
  SourceAssets assets;
  platform::IAssetLocator::SetInstance(&assets);
  // The app's words, in `--language`, as the views' {{i18n:...}} and the pages' texts are read.
  if (!i18n::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR)) {
    std::cerr << "no locales under " << PP_BROWSER_ASSETS_DIR << "\n";
    return 1;
  }
  i18n::LocalizationService::Instance().SetPreferredLanguage(options.language);
  const int width = static_cast<int>(static_cast<float>(options.width_dp) * options.ratio);
  const int height = static_cast<int>(static_cast<float>(options.height_dp) * options.ratio);
  if (!Backend::Initialize(kTitle, width, height, false)) {
    std::cerr << "no window (is DISPLAY set?)\n";
    return 1;
  }
  int windows = 0;
  if (SDL_Window** list = SDL_GetWindows(&windows); list != nullptr) {
    if (windows > 0) {
      SDL_ShowWindow(list[0]);
    }
    SDL_free(list);
  }
  ui::SetSystemInterface(Backend::GetSystemInterface());
  ui::SetRenderInterface(Backend::GetRenderInterface());
  if (!ui::Initialise()) {
    return 1;
  }
  LoadAppFonts();
  ui::Context* context = ui::CreateContext(kTitle, {width, height});
  context->SetDensityIndependentPixelRatio(options.ratio);
  context->ActivateTheme(options.theme, true);
  int status = 0;
  {
    Scene scene;
    const std::string view_key = StartScene(context, options, scene);
    ui::ElementDocument* document =
        view_key.empty()
            ? nullptr
            : context->LoadDocumentFromMemory(
                  scene.chat_page ? ChatRml(options) : PageRml(view_key, options, scene.picked, scene.stack_title),
                  std::string(PP_BROWSER_ASSETS_DIR) + "/views/page_shot.rml");
    if (document == nullptr) {
      std::cerr << "unknown page or no view: " << options.scene[0] << "\n";
      status = 2;
    } else {
      FinishScene(document, scene);
      document->Show();
      const auto draw = [context]() {
        context->Update();
        Backend::BeginFrame();
        context->Render();
        Backend::PresentFrame();
      };
      for (int frame = 0; frame < 4; ++frame) {
        draw();
      }
      if (!options.select_in.empty()) {
        if (auto* area = dynamic_cast<ui::ElementFormControlTextArea*>(document->QuerySelector(options.select_in))) {
          area->Focus();
          area->SetSelectionRange(options.select_from, options.select_to);
          if (options.menu) {
            for (int frame = 0; frame < 2; ++frame) {
              draw();
            }
            view::ContextMenuHost& menu = view::ContextMenuHost::Instance();
            menu.Install(context);
            menu.SetCompactLayout(!options.split);
            const ui::Vector2f centre = area->GetAbsoluteOffset(ui::BoxArea::Border) + area->GetBox().GetSize() * 0.5f;
            menu.ShowAt({ui::Vector2i(int(centre.x), int(centre.y)), area, context, true});
          }
        } else {
          std::cerr << "no text area matches " << options.select_in << "\n";
        }
      }
      if (!options.scroll_to.empty()) {
        if (ui::Element* target = document->QuerySelector(options.scroll_to)) {
          target->ScrollIntoView(true);
        } else {
          std::cerr << "nothing matches " << options.scroll_to << "\n";
        }
      }
      for (int frame = 0; frame < 6; ++frame) {
        draw();
        SDL_Delay(50);
      }
      std::cout << "ready" << std::endl;
      // Drawn until stdin closes (the script has taken its picture), at most a minute.
      std::atomic<bool> done{false};
      std::thread wait([&done]() {
        std::string line;
        while (std::getline(std::cin, line)) {
        }
        done = true;
      });
      wait.detach();
      for (int k = 0; k < 600 && !done; ++k) {
        draw();
        SDL_Delay(100);
      }
    }
  }
  view::DataModelHost::Instance().Clear();
  ui::Shutdown();
  Backend::Shutdown();
  platform::IAssetLocator::SetInstance(nullptr);
  return status;
}
