#include "present/chat/ChatSearch.h"

#include "common/runtime/AppRuntime.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/ThreadSearch.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatSearchRows.h"
#include "view/shell/DataModelHost.h"

#include <utility>

namespace pp::dude::present {

namespace {

/** Typing settles this long before the query is applied (plan: 250 ms, 400 if IME jumps). */
constexpr auto kSearchDebounce = std::chrono::milliseconds(250);

/** Milliseconds of a monotonic clock, for the index's rebuild spacing. */
int64_t SteadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

ChatSearch::ChatSearch(ChatSearchHost& host, ChatScreenState& chat) : host_(host), chat_(chat) {
  redirectLogger("ChatController"); // its lines stay where they were before search was its own part
}

void ChatSearch::Open(const std::string& thread_id) {
  thread_ = thread_id;
  thread_tail_.clear();
  if (auto newest = host_.Facade()->GetMessagesPage(thread_id, std::nullopt, 1); newest && !newest->empty()) {
    thread_tail_ = newest->back().id;
  }
  const uint64_t generation = session_.Open();
  query_due_.reset();
  chat_.search_query = "";
  DataModelHost::Instance().Dirty("chat", "search_query");
  ApplyView();
  focus_ = Focus::Input;
  StartIndex(generation);
}

void ChatSearch::Tick() {
  if (!session_.view().open) {
    return;
  }
  const auto search_now = std::chrono::steady_clock::now();
  if (query_due_ && search_now >= *query_due_) {
    query_due_.reset();
    session_.SetQuery(chat_.search_query.c_str());
    ApplyView();
    JumpToHit();
  }
  if (const std::optional<uint64_t> generation = session_.Tick(SteadyNowMs())) {
    StartIndex(*generation);
  }
}

void ChatSearch::OnRowsSynced(const bool thread_changed, const std::string& thread_id, const std::string& prev_tail_id,
                              const size_t prev_count, const bool rows_end_at_chat_end) {
  if (!session_.view().open) {
    return;
  }
  if (thread_changed || thread_id != thread_) {
    Close();
    return;
  }
  // Messages added or removed (not a redraw): in the rows shown, or at the chat's end when the rows shown are
  // older history.
  const std::string tail =
      chat_.messages.empty() ? std::string() : std::string(chat_.messages.back().message_id.c_str());
  bool changed = tail != prev_tail_id || chat_.messages.size() != prev_count;
  if (changed) {
    if (rows_end_at_chat_end) {
      thread_tail_ = tail; // the rows shown end at the chat's end
    }
  } else if (auto newest = host_.Facade()->GetMessagesPage(thread_id, std::nullopt, 1); newest && !newest->empty()) {
    // The rows shown did not change; they may be older history: has the chat's end moved?
    changed = newest->back().id != thread_tail_;
    thread_tail_ = newest->back().id;
  }
  if (changed) {
    OnMessagesChanged();
  }
}

void ChatSearch::OnMessageDeleted(const std::string& message_id) {
  if (session_.DropHit(message_id)) {
    (void)session_.TakeJump(); // the count follows at once; the view stays where the user is
    ApplyView();
  }
}

void ChatSearch::MarkRows(std::vector<MessageDisplayRow>& rows) const {
  if (session_.view().open) {
    MarkSearchRows(rows, hit_ids_, current_id_, folded_query_);
  }
}

std::optional<std::string> ChatSearch::FocusTarget() const {
  if (focus_ == Focus::None) {
    return std::nullopt;
  }
  return std::string(focus_ == Focus::Input ? "search-input" : "draft-input");
}

void ChatSearch::Close(const bool refocus_composer) {
  if (!session_.view().open && !chat_.search_open) {
    return;
  }
  session_.Close();
  thread_.clear();
  thread_tail_.clear();
  query_due_.reset();
  chat_.search_query = "";
  DataModelHost::Instance().Dirty("chat", "search_query");
  ApplyView();
  focus_ = refocus_composer ? Focus::Composer : Focus::None;
}

void ChatSearch::OnQueryChanged() {
  if (!session_.view().open) {
    return;
  }
  query_due_ = std::chrono::steady_clock::now() + kSearchDebounce;
}

void ChatSearch::OnEnter() {
  if (!session_.view().open) {
    return;
  }
  if (query_due_ || chat_.search_query.c_str() != session_.view().query) {
    query_due_.reset(); // typed and not yet searched: search it now, at its newest hit
    session_.SetQuery(chat_.search_query.c_str());
    ApplyView();
    JumpToHit();
    return;
  }
  Older();
}

void ChatSearch::Older() {
  session_.Older();
  ApplyView();
  JumpToHit();
}

void ChatSearch::Newer() {
  session_.Newer();
  ApplyView();
  JumpToHit();
}

void ChatSearch::ApplyView() {
  const ThreadSearchSession::View& view = session_.view();
  chat_.search_open = view.open;
  chat_.search_indexing = view.open && view.indexing;
  chat_.search_has_hits = view.hit_count > 0;
  chat_.search_can_older = view.can_older;
  chat_.search_can_newer = view.can_newer;
  std::string label;
  if (view.open) {
    if (view.indexing) {
      label = ViewText("chat.search.indexing");
    } else if (!FoldForSearch(view.query).empty()) {
      label = view.hit_count == 0 ? ViewText("chat.search.none")
                                  : ViewText("chat.search.count", {{"index", std::to_string(view.current + 1)},
                                                                   {"count", std::to_string(view.hit_count)}});
    }
  }
  chat_.search_count_label = label.c_str();

  hit_ids_.clear();
  for (const ThreadSearchHit& hit : session_.hits()) {
    hit_ids_.insert(hit.message_id);
  }
  current_id_ = session_.CurrentMessageId();
  folded_query_ = view.open ? FoldForSearch(view.query) : std::string();
  host_.SearchRedecorate(); // the rows shown now: a new query or a step changes the tint, not the rows

  for (const char* field : {"search_open", "search_indexing", "search_count_label", "search_has_hits",
                            "search_can_older", "search_can_newer"}) {
    DataModelHost::Instance().Dirty("chat", field);
  }
}

void ChatSearch::JumpToHit() {
  // Each NotFound drops one hit, so this ends.
  while (std::optional<std::string> message_id = session_.TakeJump()) {
    if (host_.SearchJumpTo(*message_id) != ChatTranscriptScroller::JumpResult::NotFound) {
      return; // jumped; or the store did not answer (not proof that it is gone: the hit stays)
    }
    session_.DropHit(*message_id); // deleted since the index was built
    ApplyView();
  }
}

void ChatSearch::StartIndex(const uint64_t generation) {
  ConversationsFacade* facade = host_.Facade();
  const std::string thread_id = thread_;
  if (!facade || thread_id.empty()) {
    return;
  }
  // Reading the whole chat decrypts every message: off the UI thread. Only the index comes back; the
  // decrypted messages die with this worker task.
  AppRuntime::PostWorkerNormal([this, facade, thread_id, generation]() {
    const auto started = std::chrono::steady_clock::now();
    std::vector<ThreadSearchEntry> index;
    size_t rows = 0;
    std::optional<std::string> failure;
    if (auto messages = facade->GetMessages(thread_id)) {
      rows = messages->size();
      index = BuildSearchIndex(*messages);
    } else {
      failure = messages.error().message;
    }
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    AppRuntime::PostUI([this, generation, index = std::move(index), rows, ms, failure]() mutable {
      if (failure) {
        // A failed read is not an empty chat: the index it would have replaced stays.
        log().warning << "chat search index failed err=" << *failure;
        if (session_.IndexFailed(generation, SteadyNowMs())) {
          ApplyView();
        }
      } else {
        log().info << "chat search index rows=" << rows << " ms=" << ms;
        // A late result (closed, or another chat since) is dropped here, before anything keeps it.
        if (session_.IndexReady(generation, std::move(index), SteadyNowMs())) {
          ApplyView();
          JumpToHit();
        }
      }
      if (const std::optional<uint64_t> next = session_.Tick(SteadyNowMs())) {
        StartIndex(*next);
      }
    });
  });
}

void ChatSearch::OnMessagesChanged() {
  if (!session_.view().open) {
    return;
  }
  if (const std::optional<uint64_t> generation = session_.MessagesChanged(SteadyNowMs())) {
    StartIndex(*generation);
  }
}

} // namespace pp::dude::present
