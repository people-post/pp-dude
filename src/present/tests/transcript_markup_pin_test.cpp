// The transcript's markup, pinned: a fixed set of messages of every kind (text, links, mentions, replies to AI, reactions,
// badges, deleted, system and control lines, calls, contact cards, transactions, pictures, videos, files, sound files,
// voice messages, send marks, a node relay), in a direct chat and in a group, drawn and compared with
// data/transcript_markup_pin.txt byte for byte. A change to the transcript's look shows here as a diff of that file:
// PP_UPDATE_TRANSCRIPT_PIN=1 rewrites it, and the diff is reviewed like code.
//
// Times and dates depend on the zone and the day the test runs: each row's own time and date labels, and every clock
// time, are replaced by placeholders before the comparison.
#include "present/chat/TranscriptRml.h"
#include "delivery/ChatPayloadCodec.h"
#include "delivery/TextSpans.h"
#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr const char* kPeer = "contact-bea";
constexpr const char* kAlice = "acct-alice";
constexpr const char* kOwner = "acct-owner";
constexpr const char* kMe = "acct-me";
constexpr int64_t kAt = 1763640000000; // 2025-11-20, inside a day whatever the zone
constexpr int64_t kMinute = 60 * 1000;

std::string PinPath() {
  return std::string(PP_SOURCE_DIR) + "/src/present/tests/data/transcript_markup_pin.txt";
}

void ReplaceAll(std::string& text, const std::string& from, const std::string& to) {
  if (from.empty()) {
    return;
  }
  for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
    text.replace(at, from.size(), to);
  }
}

std::string Dump(const std::string& title, const std::vector<MessageDisplayRow>& rows) {
  std::ostringstream out;
  out << "### " << title << " (" << rows.size() << " rows)\n";
  for (const auto& r : rows) {
    std::ostringstream line;
    line << "id=" << r.message_id.c_str() << " sender=" << r.sender_label.c_str() << " class=" << r.row_class.c_str()
         << " flags=" << r.mentions_me << r.has_reactions << r.has_actions << r.can_edit << r.bar_react << r.bar_reply
         << r.bar_forward << r.forwardable << " time=" << r.time_label.c_str() << " date=" << r.date_label.c_str()
         << " run=" << r.run_start << r.run_end << " group=" << r.group_name.c_str() << "," << r.group_name_tone << ","
         << r.group_name_in_bubble << r.group_column << r.group_avatar << "," << r.group_avatar_letter.c_str() << ","
         << r.group_avatar_src.c_str() << "," << r.group_has_icon << " mark=" << r.send_mark
         << " order=" << r.display_order << " ai_image=" << r.ai_image_json << " content=" << r.has_content << "\n"
         << r.content_rml.c_str() << "\n";
    std::string text = line.str();
    ReplaceAll(text, r.time_label.c_str(), "<time>");
    ReplaceAll(text, r.date_label.c_str(), "<date>");
    static const std::regex kClock(R"(\b\d{1,2}:\d{2}\b)");
    out << std::regex_replace(text, kClock, "<hh:mm>");
  }
  return out.str();
}

ThreadMessage Message(const std::string& id, const std::string& sender, const ChatContentType type, const int64_t at,
                      const std::string& text = {}, const std::string& payload = {}) {
  ThreadMessage message;
  message.id = id;
  message.thread_id = "thread-1";
  message.sender_contact_id = sender;
  message.content_type = type;
  message.text = text;
  message.payload_json = payload;
  message.timestamp = at;
  message.display_order = at / kMinute;
  message.transport = MessageTransport::Direct;
  return message;
}

std::string Attachment(const std::string& name, const std::string& mime, const uint64_t bytes) {
  ContentRef fields;
  fields.filename = name;
  fields.mime = mime;
  fields.byte_length = bytes;
  fields.url = "https://example.invalid/blob";
  fields.content_hash.assign(32, 1);
  fields.content_key.assign(32, 2);
  fields.blob_nonce.assign(24, 3);
  return ChatPayloadCodec::AttachmentFieldsToJson(fields);
}

TextSpan Span(const TextSpanKind kind, const size_t start, const size_t end, const std::string& account = {}) {
  TextSpan span;
  span.kind = static_cast<uint8_t>(kind);
  span.start = static_cast<uint32_t>(start);
  span.end = static_cast<uint32_t>(end);
  span.account_id = account;
  return span;
}

TranscriptRow Row(ThreadMessage message) {
  TranscriptRow row;
  row.message = std::move(message);
  return row;
}

/** Every kind of row, from a peer and from us, minutes apart so runs form and break. */
std::vector<TranscriptRow> Rows(const std::string& peer) {
  std::vector<TranscriptRow> rows;
  int64_t at = kAt;
  const auto next = [&at](const int64_t minutes = 1) { return at += minutes * kMinute; };

  rows.push_back(Row(Message("t1", peer, ChatContentType::Text, next(), "hello there")));
  rows.push_back(Row(Message("t2", peer, ChatContentType::Text, next(), "see https://example.org/a?b=1&c=<2>")));
  rows.push_back(Row(Message("t3", peer, ChatContentType::Text, next(), "\xF0\x9F\x98\x80")));
  rows.push_back(Row(Message("t4", kLocalSelfContactId, ChatContentType::Text, next(), "mine \"quoted\" & <b>")));
  rows.push_back(Row(Message("t5", kLocalSelfContactId, ChatContentType::Text, next(), "queued one")));
  rows.push_back(Row(Message("t6", kLocalSelfContactId, ChatContentType::Text, next(), "failed one")));
  {
    const std::string text = "hi @Alice and @Me @everyone";
    auto message = Message("t7", peer, ChatContentType::Text, next(10), text,
                           text_spans::ToPayloadJson(
                               text, {Span(TextSpanKind::Mention, 3, 9, kAlice),
                                      Span(TextSpanKind::Mention, 14, 17, kMe), Span(TextSpanKind::Everyone, 18, 27)}));
    rows.push_back(Row(message));
  }
  {
    auto row = Row(Message("t8", peer, ChatContentType::Text, next(), "with reactions"));
    row.reactions.push_back({"\xF0\x9F\x91\x8D", 2, true, {kMe, kAlice}});
    row.reactions.push_back({"\xE2\x9D\xA4", 1, false, {kAlice}});
    row.annotation_badges = {"pinned"};
    rows.push_back(row);
  }
  {
    auto row = Row(Message("a1", "ai", ChatContentType::Text, next(), "The answer is **42**."));
    row.asked_question = "@ai what is it?";
    rows.push_back(row);
  }
  {
    auto row = Row(Message("o1", peer, ChatContentType::Annotation, next(), "\xF0\x9F\x91\x8D"));
    row.orphan_annotation = true;
    rows.push_back(row);
  }
  rows.push_back(Row(Message("d1", peer, ChatContentType::Deleted, next())));
  rows.push_back(Row(Message("u1", peer, ChatContentType::Unsupported, next())));
  rows.push_back(Row(Message("s1", "system", ChatContentType::System, next(), "Bea changed the group name")));
  {
    auto row = Row(Message("c1", peer, ChatContentType::System, next(), "control"));
    row.control = true;
    rows.push_back(row);
  }
  {
    ChatContactCardFields card;
    card.display_name = "Carol <C>";
    card.card_json = R"({"account_id":"acct-carol"})";
    rows.push_back(Row(Message("k1", peer, ChatContentType::ContactCard, next(), "",
                               ChatPayloadCodec::ContactCardFieldsToJson(card))));
  }
  rows.push_back(Row(Message("x1", peer, ChatContentType::CryptoTx, next(), "Sent 5 PP",
                             R"({"chain_id":"pp","asset":"PP","amount":"5","direction":"out","status":"confirmed"})")));
  rows.push_back(
      Row(Message("p1", peer, ChatContentType::Attachment, next(), "", Attachment("a.jpg", "image/jpeg", 50000))));
  rows.push_back(
      Row(Message("p2", peer, ChatContentType::Attachment, next(), "", Attachment("b.png", "image/png", 9000000))));
  rows.push_back(Row(Message("p3", kLocalSelfContactId, ChatContentType::Attachment, next(), "",
                             Attachment("huge.jpg", "image/jpeg", 50000))));
  rows.push_back(
      Row(Message("v1", peer, ChatContentType::Attachment, next(), "", Attachment("c.mp4", "video/mp4", 900000))));
  rows.push_back(Row(Message("v2", peer, ChatContentType::Attachment, next(), "",
                             Attachment("big.mov", "video/quicktime", 90000000))));
  rows.push_back(
      Row(Message("f1", peer, ChatContentType::Attachment, next(), "", Attachment("d.pdf", "application/pdf", 90000))));
  rows.push_back(Row(Message("f2", peer, ChatContentType::Attachment, next(), "",
                             Attachment("e & f.zip", "application/zip", 123456789))));
  rows.push_back(
      Row(Message("m1", peer, ChatContentType::Attachment, next(), "", Attachment("song.mp3", "audio/mpeg", 3000000))));
  rows.push_back(Row(
      Message("w1", peer, ChatContentType::Attachment, next(), "", Attachment("voice-3000.ogg", "audio/ogg", 20000))));
  rows.push_back(Row(Message("w2", kLocalSelfContactId, ChatContentType::Attachment, next(), "",
                             Attachment("voice-61000.ogg", "audio/ogg", 90000))));
  {
    auto message = Message("n1", peer, ChatContentType::Text, next(120), "via the node");
    message.transport = MessageTransport::Relay;
    message.relays = {"node-1"};
    rows.push_back(Row(message));
  }
  rows.push_back(Row(Message("t9", peer, ChatContentType::Text, next(), "last of a run")));
  return rows;
}

TranscriptFacts Facts(const bool group) {
  TranscriptFacts facts;
  facts.sender_label = [](const std::string& id) { return "Name of " + id; };
  facts.sender_icon = [](const std::string& id) {
    return id == kAlice ? std::string("/icons/alice.png") : std::string();
  };
  facts.sender_stable_id = [](const std::string& id) { return "stable-" + id; };
  facts.card_account = [](const std::string& message_id, const ChatContactCardFields&) {
    return message_id == "k1" ? std::string("acct-carol") : std::string();
  };
  facts.control_line = [](const ThreadMessage& message) -> std::optional<std::string> {
    if (message.id == "c1") {
      return std::string("Bea started a call");
    }
    return std::nullopt;
  };
  facts.attachment = [](const ThreadMessage& message) {
    TranscriptAttachmentView view;
    view.state = AttachmentDownloadState::Ready;
    view.image_width = 4032;
    view.image_height = 3024;
    if (message.id == "p1") {
      view.local_path = "/x/a.jpg";
    } else if (message.id == "p2") {
      view.picture_placeholder = true;
    } else if (message.id == "p3") {
      view.inline_image_ok = false;
    } else if (message.id == "v1") {
      view.poster_path = "/x/poster.jpg";
      view.image_width = 1080;
      view.image_height = 1920;
    } else if (message.id == "v2") {
      view.state = AttachmentDownloadState::Pending;
      view.on_demand = true;
    } else if (message.id == "f1") {
      view.local_path = "/x/d.pdf";
    } else if (message.id == "f2") {
      view.state = AttachmentDownloadState::Downloading;
      view.download_percent = 42;
      view.download_key = "dl-f2";
    } else if (message.id == "m1") {
      view.local_path = "/x/song.mp3";
      view.audio_title = "A <Song>";
      view.audio_artist = "Someone";
      view.audio_duration_ms = 185000;
    } else {
      view.local_path = "/x/" + message.id;
    }
    return view;
  };
  facts.member_name = [](const std::string& account) { return "Member " + account; };
  facts.local_account = kMe;
  facts.voice_supported = true;
  facts.voice_max_seconds = 60;
  facts.voice_state = [](const std::string& message_id) {
    VoiceBubbleState state;
    if (message_id == "w1") {
      state.playing = true;
      state.position_ms = 1000;
      state.duration_ms = 3000;
    }
    return state;
  };
  facts.audio_files_play = true;
  facts.thread_is_group = group;
  facts.can_edit = [](const std::string& message_id) { return message_id == "t4"; };
  facts.bar_offer = [](const std::string& message_id) {
    return TranscriptFacts::MessageBarOffer{.react = message_id != "t5", .reply = message_id == "t1"};
  };
  facts.send_mark = [](const ThreadMessage& message) {
    if (message.id == "t5") {
      return SendMark::Queued;
    }
    return message.id == "t6" ? SendMark::Failed : SendMark::None;
  };
  return facts;
}

MentionRoster Roster() {
  MentionRoster roster;
  roster.members = {kOwner, kMe, kAlice, kPeer};
  roster.everyone_senders = {kPeer};
  roster.local_account = kMe;
  return roster;
}

TEST(TranscriptMarkupPin, EveryKindOfRowDrawsAsPinned) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  const ViaNodeLabel via_node = [](const ThreadMessage& message) {
    return message.relays.empty() ? std::string() : std::string("Via your node");
  };
  std::string drawn = Dump("direct", RenderTranscript(Rows(kPeer), Facts(false), std::nullopt, via_node));
  drawn += Dump("group", RenderTranscript(Rows(kAlice), Facts(true), Roster(), via_node));

  if (std::getenv("PP_UPDATE_TRANSCRIPT_PIN")) {
    std::ofstream(PinPath(), std::ios::binary) << drawn;
    GTEST_SKIP() << "rewrote " << PinPath();
  }
  std::ifstream in(PinPath(), std::ios::binary);
  ASSERT_TRUE(in) << PinPath() << " is missing: run with PP_UPDATE_TRANSCRIPT_PIN=1";
  std::ostringstream pinned;
  pinned << in.rdbuf();
  std::string expected = pinned.str();
  expected.erase(std::remove(expected.begin(), expected.end(), '\r'), expected.end());
  EXPECT_EQ(drawn, expected) << "the transcript's markup changed; PP_UPDATE_TRANSCRIPT_PIN=1 rewrites the pin";
}

} // namespace
} // namespace pp::dude::present
