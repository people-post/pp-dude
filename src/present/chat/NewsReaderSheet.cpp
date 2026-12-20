#include "present/chat/NewsReaderSheet.h"

#include "conversation/types/ThreadRecordTypes.h"
#include "i18n/LocalizationService.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/chat/ChatAnswer.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatDataModel.h"
#include "view/shell/DataModelHost.h"

#include <string_view>
#include <utility>

namespace pp::dude::present {

NewsReaderSheet::NewsReaderSheet(NewsReaderHost& host, const ShellNavigationPorts& navigation,
                                 const FlowCoordinatorPorts& flow, ChatScreenState& chat,
                                 const std::map<std::string, std::vector<MarkdownLink>>& chat_links)
    : host_(host), navigation_(navigation), flow_(flow), chat_(chat), chat_links_(chat_links) {
  redirectLogger("ChatController"); // its lines stay where they were before the reader was its own part
}

void NewsReaderSheet::Open(const std::string& thread_id, const std::string& entry_id,
                           const std::vector<MarkdownLink>& links, const MarkdownLink& tapped) {
  ConversationsFacade* facade = host_.Facade();
  if (!host_.MessagingIsReady() || !facade || !navigation_.push_layer) {
    return;
  }
  if (layer_ < 0 && flow_.is_modal_active && flow_.is_modal_active()) {
    return; // another modal panel holds the modal slot (Escape / Back): the reader waits for it to close
  }
  OpenReader reader;
  reader.thread_id = thread_id;
  for (const MarkdownLink& item : NewsItemsOf(links)) {
    if (item.news_ordinal == tapped.news_ordinal) {
      reader.index = reader.items.size();
    }
    reader.items.push_back({item.url, item.label});
  }
  if (reader.items.empty()) {
    return;
  }
  if (reader.items.size() == 1) {
    // A news pick: its link says "View details"; the title is the pick's own headline.
    auto message = facade->GetMessage(thread_id, entry_id);
    reader.items[0].title = NewsPickTitle(message && *message ? (*message)->text : std::string(), reader.items[0].url);
  }
  const size_t index = reader.index;
  reader_ = std::move(reader);
  ShowItem(index);
  if (!reader_ || layer_ >= 0) {
    return; // "wait for this answer" (the sheet does not open), or the sheet is already up
  }
  PaneSpec spec;
  spec.key = "news_reader";
  spec.rml_path = "news_reader"; // a key (ViewCatalog)
  spec.page_sheet = true;
  spec.modal = true; // the desktop panel blocks the whole window (phones: the page sheet above)
  layer_ = navigation_.push_layer(spec);
  if (layer_ < 0) {
    reader_.reset(); // no sheet: a read that started goes on and is stored, the reader state goes
    Apply();
    return;
  }
  if (flow_.begin_modal) {
    // Closed by a swipe, its X or a notification tap: the read goes on and is stored; only the sheet goes.
    flow_.begin_modal(layer_, {}, [this]() {
      layer_ = -1;
      reader_.reset();
      Apply();
    });
  }
}

void NewsReaderSheet::ShowItem(const size_t index, const bool retry) {
  if (!reader_ || index >= reader_->items.size()) {
    return;
  }
  const std::string thread_id = reader_->thread_id;
  const NewsItem item = reader_->items[index];
  const auto reading = reading_url_.find(thread_id);
  switch (DecideNewsTapFor(ReadsOf(thread_id), item.url,
                           reading == reading_url_.end() ? std::string() : reading->second,
                           host_.NewsReadMustWait(thread_id))) {
    case NewsTap::Wait:
      host_.NewsToast(ViewText("chat.news.wait")); // nothing is asked; an open sheet stays on the item it shows
      if (layer_ < 0) {
        reader_.reset(); // never opened
      }
      return;
    case NewsTap::StartRead:
      if (host_.NewsStartRead(thread_id,
                              NewsReadRequestText(item.url, LocalizationService::Instance().ResolvedLanguage()),
                              item.title, retry) != SubmitOutcome::Started) {
        host_.NewsToast(ViewText("chat.news.wait"));
        if (layer_ < 0) {
          reader_.reset(); // never opened
        }
        return;
      }
      reading_url_[thread_id] = item.url;
      break;
    case NewsTap::ShowStored:
    case NewsTap::ShowReading:
      break;
  }
  reader_->index = index;
  Apply();
}

void NewsReaderSheet::Step(const int step) {
  if (!reader_ || !chat_.news_reader_has_nav) {
    return;
  }
  if ((step < 0 && !chat_.news_reader_can_prev) || (step > 0 && !chat_.news_reader_can_next)) {
    return;
  }
  ShowItem(step < 0 ? reader_->index - 1 : reader_->index + 1);
}

void NewsReaderSheet::Retry() {
  if (!reader_ || !chat_.news_reader_can_retry) {
    return;
  }
  if (!NewsRetryTakesTap(failed_since_, std::chrono::steady_clock::now())) {
    log().debug << "news retry tap ignored: the failure showed less than 1 s ago";
    return;
  }
  // The decision a tap on an unread item takes: read it now, or the "wait" pill (nothing asked, the sheet stays).
  ShowItem(reader_->index, /*retry=*/true);
}

void NewsReaderSheet::OpenOriginal() {
  if (!reader_ || reader_->index >= reader_->items.size()) {
    return;
  }
  host_.NewsOpenTrustedUrl(reader_->items[reader_->index].url); // a news item of the AI assistant's own answer
}

void NewsReaderSheet::Close() {
  reader_.reset();
  if (layer_ >= 0) {
    const int layer = layer_;
    layer_ = -1;
    if (flow_.end_modal) {
      flow_.end_modal();
    }
    if (navigation_.close_layer) {
      navigation_.close_layer(layer);
    }
  }
  Apply();
}

void NewsReaderSheet::Apply() {
  const bool was_failed = chat_.news_reader_failed;
  chat_.news_reader_title = "";
  chat_.news_reader_translated = false;
  chat_.news_reader_loading = false;
  chat_.news_reader_failed = false;
  chat_.news_reader_can_retry = false;
  chat_.news_reader_body_rml = ""; // the digest is bound only while it shows (and never kept under a lock)
  chat_.news_reader_has_nav = false;
  chat_.news_reader_can_prev = false;
  chat_.news_reader_can_next = false;
  if (reader_ && reader_->index < reader_->items.size()) {
    const NewsItem& item = reader_->items[reader_->index];
    chat_.news_reader_title = item.title.c_str();
    const auto reading = reading_url_.find(reader_->thread_id);
    const auto stream = streams_.find(reader_->thread_id);
    const NewsReaderShows shows = NewsReaderShowsFor(
        ReadsOf(reader_->thread_id), item.url, reading == reading_url_.end() ? std::string() : reading->second,
        stream == streams_.end() ? std::string_view() : std::string_view(stream->second.text));
    if (stream != streams_.end()) {
      stream->second.Drawn(std::chrono::steady_clock::now()); // the sheet is up to date with this read
    }
    // The digest is untrusted web text: nothing in it is tappable ("Open original" is the way to the article). The
    // text a read streams is shown the same way, and replaced by the stored digest (done's text) when the read ends.
    if (shows.digest) {
      chat_.news_reader_body_rml = MarkdownToRml(shows.digest->text, MarkdownOptions{.links = false}).rml.c_str();
    } else if (!shows.partial.empty()) {
      chat_.news_reader_body_rml = MarkdownToRml(shows.partial, MarkdownOptions{.links = false}).rml.c_str();
    }
    chat_.news_reader_translated = shows.translated;
    chat_.news_reader_loading = shows.loading;
    chat_.news_reader_failed = shows.failed;
    chat_.news_reader_can_retry = shows.can_retry;
    const NewsNav nav = NewsNavFor(reader_->index, reader_->items.size(), shows.reading);
    chat_.news_reader_has_nav = nav.shown;
    chat_.news_reader_can_prev = nav.can_prev;
    chat_.news_reader_can_next = nav.can_next;
  }
  if (!chat_.news_reader_failed) {
    failed_since_.reset();
  } else if (!was_failed || !failed_since_) {
    failed_since_ = std::chrono::steady_clock::now(); // "Try again" takes taps 1 s from now
  }
  for (const char* field : {"news_reader_title", "news_reader_translated", "news_reader_loading", "news_reader_failed",
                            "news_reader_can_retry", "news_reader_body_rml", "news_reader_has_nav",
                            "news_reader_can_prev", "news_reader_can_next"}) {
    DataModelHost::Instance().Dirty("chat", field);
  }
}

const NewsReads& NewsReaderSheet::ReadsOf(const std::string& thread_id) {
  static const NewsReads kNone;
  auto found = reads_.find(thread_id);
  if (found != reads_.end()) {
    return found->second;
  }
  ConversationsFacade* facade = host_.Facade();
  if (!host_.MessagingIsReady() || !facade || !host_.MessagingReady() || thread_id.empty()) {
    return kNone; // locked or not set up: nothing is read, and nothing is remembered as "none read"
  }
  // Once per chat (until it is locked, cleared or deleted): only its hidden news rows are read and decrypted.
  auto rows = facade->GetMessagesByGeneration(thread_id, {kNewsRequestGeneration, kNewsDigestGeneration,
                                                          kNewsDigestTranslatedGeneration, kNewsFailedGeneration});
  if (!rows) {
    return kNone;
  }
  return reads_.emplace(thread_id, ScanNewsReads(*rows)).first->second;
}

void NewsReaderSheet::MarkReadItems(std::vector<MessageDisplayRow>& rows, const std::string& thread_id,
                                    const std::map<std::string, std::string>& news_texts) {
  if (thread_id.empty() || news_texts.empty()) {
    return;
  }
  const NewsReads& reads = ReadsOf(thread_id);
  if (reads.digests.empty()) {
    return;
  }
  for (MessageDisplayRow& row : rows) {
    const auto text = news_texts.find(row.message_id.c_str());
    if (text == news_texts.end()) {
      continue;
    }
    // The link table the click uses when it is known; else parsed from the stored text (a bubble drawn with news
    // items was stored as one; only the class changes here, a click still goes through ChatLinksOf).
    const auto cached = chat_links_.find(text->first);
    const std::vector<MarkdownLink> parsed =
        cached == chat_links_.end() ? RecoverChatLinks(text->second, /*news_links=*/true) : std::vector<MarkdownLink>{};
    const std::vector<MarkdownLink>& links = cached == chat_links_.end() ? parsed : cached->second;
    row.content_rml = MarkNewsLinksRead(std::string(row.content_rml.c_str()), links, [&reads](const std::string& url) {
                        return reads.IsRead(url);
                      }).c_str();
  }
}

void NewsReaderSheet::OnReadText(const std::string& thread_id, const std::string& text_so_far) {
  if (reading_url_.count(thread_id) == 0) {
    return; // no read of this screen runs there (it ended, or the chat was deleted)
  }
  streams_[thread_id].Grow(text_so_far);
  DrawStream();
}

void NewsReaderSheet::DrawStream() {
  if (!reader_) {
    return; // the sheet is closed: the text gathers, and shows when it opens on that item again
  }
  const auto stream = streams_.find(reader_->thread_id);
  if (stream != streams_.end() && stream->second.DrawDue(std::chrono::steady_clock::now())) {
    Apply();
  }
}

void NewsReaderSheet::OnReadEnded(const std::string& thread_id) {
  const auto reading = reading_url_.find(thread_id);
  if (reading == reading_url_.end()) {
    return;
  }
  reading_url_.erase(reading);
  // What was streamed is never kept: the stored answer (done's text, or none) is what the reader shows now.
  streams_.erase(thread_id);
  // What the read stored is among the newest rows (its request, then the answer): added to what the chat has read,
  // with no rescan. A failed read adds nothing (the item stays unread).
  ConversationsFacade* facade = host_.Facade();
  if (const auto known = reads_.find(thread_id); known != reads_.end() && facade && host_.MessagingReady()) {
    constexpr size_t kTurnRows = 8;
    if (auto newest = facade->GetMessagesPage(thread_id, std::nullopt, kTurnRows)) {
      for (auto& [url, digest] : ScanNewsReads(*newest).digests) {
        known->second.digests.insert_or_assign(url, std::move(digest));
      }
    } else {
      reads_.erase(known); // read again when next needed
    }
  }
  if (reader_ && reader_->thread_id == thread_id) {
    Apply(); // the digest, or the fixed "couldn't get the article text" line
  }
  if (thread_id == host_.ActiveThreadId()) {
    host_.SyncDisplayFromThread(); // the item turns grey in its list ...
    DirtyChatTurns();              // ... drawn now, also with the sheet closed (nothing else redraws the rows then)
  }
}

void NewsReaderSheet::OnChatDeleted(const std::string& thread_id) {
  if (reader_ && reader_->thread_id == thread_id) {
    Close(); // its digest went with the chat
  }
  reading_url_.erase(thread_id);
  reads_.erase(thread_id);
  streams_.erase(thread_id);
}

void NewsReaderSheet::OnChatCleared(const std::string& thread_id) {
  if (reader_ && reader_->thread_id == thread_id) {
    Close(); // its digest was cleared with the chat
  }
  reads_.erase(thread_id);
}

void NewsReaderSheet::OnLocked() {
  if (layer_ >= 0 || reader_) {
    Close(); // the digest on screen is plaintext: it goes with the lock
  }
  reads_.clear();
  streams_.clear(); // so is a read's text streamed so far
}

void NewsReaderSheet::ForgetAll() {
  Close();
  reading_url_.clear();
  reads_.clear();
  streams_.clear();
}

} // namespace pp::dude::present
