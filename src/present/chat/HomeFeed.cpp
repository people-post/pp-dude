#include "present/chat/HomeFeed.h"

#include "ai/hub/ArticleFeedFetch.h"
#include "common/Utilities.h"
#include "common/ValueJson.h"
#include "common/runtime/AppRuntime.h"
#include "config/SessionStore.h"
#include "core/people/AvatarGlyph.h"
#include "core/people/ContactIdentity.h"
#include "core/people/ContactTypes.h"
#include "core/product/DevTools.h"
#include "i18n/LocalizationService.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/ErrorText.h"
#include "present/SessionListText.h"
#include "present/chat/SessionRowDisplay.h"
#include "product/DemoDataSeeder.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/SuggestionPayload.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/FavoritesRowModel.h"

#include <algorithm>
#include <ctime>
#include <utility>

namespace pp::dude::present {

HomeFeed::HomeFeed(HomeFeedHost& host, ChatShellState& shell) : host_(host), shell_(shell) {
  redirectLogger("ChatController"); // its lines stay where they were before Home was its own part
}

void HomeFeed::ApplyToday(const ChatListScreen& list) {
  std::tm now{};
  if (pp::civil_time::LocalTime(static_cast<std::time_t>(util::NowUnixMs() / 1000), &now)) {
    shell_.home_date_label = HomeDateLabel(now).c_str();
  }
  // The archived list replaces the rows while it shows: the Today widgets keep what the main list said.
  if (list.showing_archived) {
    return;
  }
  const HomeWidgetLayout layout = Layout();
  // The newest mention, read or not, keeps the Mentions widget while it is recent (only read when it is kept).
  const std::optional<IThreadMentionsStore::Mention> latest_mention =
      layout.Kept(kHomeWidgetMentions) && host_.MessagingIsReady() && host_.Facade() ? host_.Facade()->LatestMention()
                                                                                     : std::nullopt;
  summary_ = SummarizeHomeToday(list.rows, layout, latest_mention, util::NowUnixMs());
  shell_.home_recent.clear();
  for (const ChatSessionRow& from : summary_.recent) {
    shell_.home_recent.push_back(ToSessionDisplayRow(from));
  }
  shell_.home_mentions = summary_.mentions.count;
  shell_.home_mentions_where = summary_.mentions.preview.empty()
                                   ? summary_.mentions.title.c_str()
                                   : (summary_.mentions.title + " · " + summary_.mentions.preview).c_str();
  shell_.home_new_people = summary_.new_contacts;
  shell_.home_security_ok = host_.ProfileStore() && host_.ProfileStore()->Snapshot().profile_prefs.recovery_phrase_seen;
  // The widgets page is off until it gets its own page: the stored preference is kept but never read here.
  constexpr bool kWidgetsPageOnHome = false;
  shell_.home_show_dynamic =
      kWidgetsPageOnHome && host_.ProfileStore() && host_.ProfileStore()->Snapshot().profile_prefs.home_show_dynamic;
  if (layout.Kept(kHomeWidgetFavorites)) {
    ApplyFavorites(list.rows);
  } else {
    favorites_.clear();
    shell_.home_favorites.clear();
  }
  ApplyWidgets();
  RefreshCalls(); // a missed call arrives as a chat change
}

void HomeFeed::ApplyFavorites(const std::vector<ChatSessionRow>& rows) {
  const std::vector<std::string> starred = host_.ProfileStore()
                                               ? host_.ProfileStore()->Snapshot().profile_prefs.starred_contacts
                                               : std::vector<std::string>{};
  // A starred contact with no chat yet is looked up (the contacts store; a handful at most).
  std::vector<HomeFavorite> without_chat;
  if (host_.Facade()) {
    for (const std::string& id : StarredWithoutChat(rows, starred)) {
      auto contact = host_.Facade()->GetContact(id);
      if (!contact || !*contact || (*contact)->trust == TrustLevel::Blocked) {
        continue;
      }
      std::string title = ContactEffectiveTitle(**contact);
      if (title.empty()) {
        title = ViewText("people_picker.unnamed");
      }
      const AvatarGlyph glyph = MakeAvatarGlyph(title, ContactAvatarStableId(**contact));
      without_chat.push_back({.contact_id = id,
                              .thread_id = {},
                              .title = title,
                              .avatar_letter = glyph.letter,
                              .avatar_tone = glyph.tone,
                              .icon_path = host_.Parts().people->ContactIconPath(id)});
    }
  }
  favorites_ = HomeFavorites(rows, starred, without_chat);
  SyncFavoriteSize();
  shell_.home_favorites.clear();
  for (const HomeFavorite& favorite : favorites_) {
    shell_.home_favorites.push_back({.contact_id = favorite.contact_id.c_str(),
                                     .title = favorite.title.c_str(),
                                     .avatar_letter = favorite.avatar_letter.c_str(),
                                     .avatar_tone = favorite.avatar_tone,
                                     .has_icon = !favorite.icon_path.empty(),
                                     .icon_src = favorite.icon_path.c_str(),
                                     .suggested = favorite.suggested});
  }
}

void HomeFeed::SyncFavoriteSize() {
  const std::optional<float> width_dp = host_.HomePageWidthDp();
  if (!width_dp) {
    return;
  }
  const int avatar = FavoritesRowModel::AvatarDp(*width_dp);
  const ui::String size = (std::to_string(avatar) + "dp").c_str();
  if (size == shell_.home_fav_avatar) {
    return;
  }
  shell_.home_fav_avatar = size;
  shell_.home_fav_avatar_radius = (std::to_string((avatar + 1) / 2) + "dp").c_str();
  DataModelHost::Instance().Dirty("shell", "home_fav_avatar");
  DataModelHost::Instance().Dirty("shell", "home_fav_avatar_radius");
}

void HomeFeed::ApplyWidgets() {
  const int64_t now_ms = util::NowUnixMs();
  const HomeWidgetLayout layout = Layout();
  const std::vector<HomeBriefItem> top =
      layout.Kept(kHomeWidgetBrief) ? HomeBriefTop(brief_, BriefFeed()) : std::vector<HomeBriefItem>{};
  shell_.home_brief.clear();
  for (const HomeBriefItem& item : top) {
    shell_.home_brief.push_back({.title = item.title.c_str(), .meta = HomeBriefMeta(item, now_ms).c_str()});
  }
  const HomeCalls calls =
      layout.Kept(kHomeWidgetCalls) ? SummarizeHomeCalls(calls_, LocalMidnightMs(now_ms), now_ms) : HomeCalls{};
  shell_.home_missed_calls = calls.missed_today;
  shell_.home_calls_latest = "";
  if (calls.latest) {
    // The chat's name as the Chats list shows it (the DM or the group); none when the chat is gone.
    std::string name;
    for (const SessionDisplayRow& row : shell_.sessions) {
      if (row.id.c_str() == calls.latest->thread_id) {
        name = row.title.c_str();
        break;
      }
    }
    std::string line = ViewText(calls.latest->video ? "home.calls.video" : "home.calls.voice");
    if (!name.empty()) {
      line = name + " · " + line;
    }
    line += " · " + SessionDateLabel(calls.latest->at_ms, now_ms);
    shell_.home_calls_latest = ViewText("home.calls.latest", {{"call", line}}).c_str();
  }
  shell_.home_widgets.clear();
  for (const std::string& id : ShownHomeWidgets(layout, HomeWidgetDataOf(summary_, calls, top.size()))) {
    shell_.home_widgets.push_back({.id = id.c_str(), .wide = HomeWidgetWide(id)});
  }
  ApplyEditRows(edit_drag_ ? *edit_drag_ : layout);
}

void HomeFeed::ApplyEditRows(const HomeWidgetLayout& layout) {
  shell_.home_edit_on.clear();
  shell_.home_edit_off.clear();
  for (const std::string& id : layout.order) {
    HomeEditRow row{.id = id.c_str(),
                    .name = ViewText("home.widget." + id).c_str(),
                    .size = ViewText(HomeWidgetWide(id) ? "home_edit.wide" : "home_edit.small").c_str()};
    (layout.Kept(id) ? shell_.home_edit_on : shell_.home_edit_off).push_back(std::move(row));
  }
  shell_.home_edit_dragging = edit_drag_ ? edit_drag_id_.c_str() : "";
}

void HomeFeed::OnEditDragStart(const std::string& id) {
  const HomeWidgetLayout layout = Layout();
  if (!layout.Kept(id)) {
    return;
  }
  edit_drag_ = layout;
  edit_drag_id_ = id;
  ApplyEditRows(*edit_drag_);
  DirtyShell();
}

std::optional<size_t> HomeFeed::EditHeldSlot() const {
  if (!edit_drag_) {
    return std::nullopt;
  }
  const std::vector<std::string> on_home = edit_drag_->OnHome();
  const auto at = std::find(on_home.begin(), on_home.end(), edit_drag_id_);
  if (at == on_home.end()) {
    return std::nullopt;
  }
  return static_cast<size_t>(at - on_home.begin());
}

void HomeFeed::OnEditMove(const size_t slot) {
  if (!edit_drag_) {
    return;
  }
  edit_drag_ = MoveHomeWidget(*edit_drag_, edit_drag_id_, slot);
  ApplyEditRows(*edit_drag_);
  DirtyShell();
}

void HomeFeed::OnEditDragEnd() {
  if (!edit_drag_) {
    return;
  }
  const HomeWidgetLayout dragged = *edit_drag_;
  edit_drag_.reset();
  edit_drag_id_.clear();
  SaveLayout(dragged);
  ApplyWidgets(); // the lifted row comes down even when the order did not change
  DirtyShell();
}

void HomeFeed::RefreshCalls() {
  // The widgets are read only while Home shows them; a removed Calls widget is not read.
  if (calls_reading_) {
    calls_again_ = true; // a call may have been stored after that read began
    return;
  }
  if (!host_.ChromeSnapshot().home_shows_widgets || host_.ChromeSnapshot().nav_tab != NavTab::Home ||
      !Layout().Kept(kHomeWidgetCalls)) {
    return;
  }
  std::function<std::vector<call_queries::RecentCall>()> read = host_.HomeRecentCallsReader(kHomeCallsRead);
  if (!read) {
    return;
  }
  calls_reading_ = true;
  AppRuntime::PostWorkerAndReplyOnUI<std::vector<call_queries::RecentCall>>(
      WorkerLane::Background, [read = std::move(read)]() { return read(); },
      [this](std::vector<call_queries::RecentCall> calls) {
        calls_reading_ = false;
        if (calls != calls_) {
          calls_ = std::move(calls);
          ApplyWidgets();
          DirtyShell();
        }
        if (std::exchange(calls_again_, false)) {
          RefreshCalls();
        }
      });
}

void HomeFeed::OnPrefsChanged() {
  ApplyToday(host_.HomeChatList());
  DirtyShell();
}

HomeWidgetLayout HomeFeed::Layout() const {
  if (!host_.ProfileStore()) {
    return HomeWidgetLayoutFrom({}, {});
  }
  const ProfilePreferences& prefs = host_.ProfileStore()->Snapshot().profile_prefs;
  return HomeWidgetLayoutFrom(prefs.home_widgets_order, prefs.home_widgets_hidden);
}

void HomeFeed::OpenEdit() {
  if (edit_layer_ >= 0) {
    return;
  }
  ApplyWidgets();
  DirtyShell();
  PaneSpec spec;
  spec.key = "home_edit";
  spec.page_sheet = true;
  edit_layer_ = host_.HomeOpenSheet(spec, [this]() { edit_layer_ = -1; });
}

void HomeFeed::SaveLayout(const HomeWidgetLayout& layout) {
  if (!host_.ProfileStore() || layout == Layout()) {
    return;
  }
  ProfilePreferences prefs = host_.ProfileStore()->Snapshot().profile_prefs;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  prefs.home_widgets_hidden = HiddenHomeWidgets(layout);
  prefs.home_widgets_order = layout.order;
  if (auto saved = host_.ProfileStore()->SaveProfilePrefs(prefs); !saved) {
    log().warning << "Edit Home: could not save the choice: " << saved.error().message;
    host_.HomeToast(FailWithError(saved.error()));
    return;
  }
  // A widget put back is computed again; Calls and Today's briefs read / fetch when they need to.
  ApplyToday(host_.HomeChatList());
  DirtyShell();
  RefreshBrief();
}

std::string HomeFeed::BriefFeed() {
  return ArticleFeedName(LocalizationService::Instance().ResolvedLanguage());
}

void HomeFeed::RefreshBrief() {
  // Only where Home shows its widgets; elsewhere Home is the centred composer.
  if (!host_.Facade() || !host_.ChromeSnapshot().home_shows_widgets) {
    return;
  }
  const std::string profile_dir = host_.Facade()->ProfileDataDir();
  if (profile_dir.empty()) {
    return;
  }
  if (profile_dir != brief_dir_) {
    brief_dir_ = profile_dir;
    brief_ = LoadHomeBriefCache(profile_dir);
    brief_failed_ms_ = 0;
    ApplyWidgets();
    DirtyShell();
  }
  const std::string feed = BriefFeed();
  const int64_t now_ms = util::NowUnixMs();
  // The demo app has no network: DemoDataSeeder's made-up headlines stand in for the feed.
  if constexpr (kUiDemoBuild) {
    if (brief_.feed != feed) {
      // As the feed would send them, so the items go through the same reading as a real answer.
      std::vector<Value> articles;
      for (const DemoHeadline& line : DemoBriefHeadlines(feed == "cn")) {
        Object article;
        article.set("title", std::string(line.title));
        article.set("link_to", std::string(line.url));
        article.set("created_at", now_ms - int64_t{line.minutes_ago} * 60 * 1000);
        articles.push_back(ObjectValue(std::move(article)));
      }
      Object doc;
      doc.set("articles", ArrayValue(std::move(articles)));
      brief_ = {.fetched_at_ms = now_ms,
                .feed = feed,
                .items = ParseHomeBriefArticles(DumpJson(doc)).value_or(std::vector<HomeBriefItem>{})};
      ApplyWidgets();
      DirtyShell();
    }
    return;
  }
  // A widget the user removed is not fetched.
  if (!ShouldFetchHomeBrief(Layout().Kept(kHomeWidgetBrief), brief_fetching_, brief_failed_ms_, brief_, feed, now_ms,
                            util::MonotonicNowMs())) {
    return;
  }
  brief_fetching_ = true;
  const AppConfig config = host_.ProfileStore()->Snapshot().config;
  const Object arguments = ArticleFeedArguments(LocalizationService::Instance().ResolvedLanguage());
  // The worker's answer: the new cache, or why there is none.
  using Fetched = std::pair<std::optional<HomeBriefCache>, std::string>;
  AppRuntime::PostWorkerAndReplyOnUI<Fetched>(
      WorkerLane::Background,
      [config, arguments, feed, profile_dir]() -> Fetched {
        auto answer = FetchArticleFeed(config, arguments);
        if (!answer) {
          return {std::nullopt, answer.error().message};
        }
        auto items = ParseHomeBriefArticles(*answer);
        if (!items) {
          return {std::nullopt, "the feed answer is not an article list"};
        }
        HomeBriefCache cache;
        cache.fetched_at_ms = util::NowUnixMs();
        cache.feed = feed;
        cache.items = std::move(*items);
        std::string note;
        if (auto saved = SaveHomeBriefCache(profile_dir, cache); !saved) {
          note = "cache not saved: " + saved.error().message;
        }
        return {std::move(cache), std::move(note)};
      },
      [this, profile_dir](Fetched fetched) {
        brief_fetching_ = false;
        if (!fetched.second.empty()) {
          log().info << "Home briefs: " << fetched.second;
        }
        if (profile_dir != brief_dir_) {
          return; // another profile is open now
        }
        if (!fetched.first) {
          brief_failed_ms_ = util::MonotonicNowMs();
          return;
        }
        brief_failed_ms_ = 0;
        brief_ = std::move(*fetched.first);
        ApplyWidgets();
        DirtyShell();
      });
}

void HomeFeed::OpenBrief(const int index) {
  const std::vector<HomeBriefItem> top = HomeBriefTop(brief_, BriefFeed());
  if (index < 0 || static_cast<size_t>(index) >= top.size()) {
    return;
  }
  if (!top[static_cast<size_t>(index)].url.empty()) {
    host_.HomeOpenTrustedUrl(top[static_cast<size_t>(index)].url); // our own brief feed
    return;
  }
  host_.HomeAskBriefs();
}

void HomeFeed::OpenNewPeople() {
  if (!summary_.first_stranger_thread_id.empty()) {
    host_.HomeOpenChat(summary_.first_stranger_thread_id);
  }
}

void HomeFeed::OpenFavorite(const int index) {
  if (index < 0 || static_cast<size_t>(index) >= favorites_.size()) {
    return;
  }
  const HomeFavorite& favorite = favorites_[static_cast<size_t>(index)];
  if (!favorite.thread_id.empty()) {
    host_.HomeOpenChat(favorite.thread_id);
  } else {
    host_.HomeMessageContact(favorite.contact_id);
  }
}

void HomeFeed::OpenCalls() {
  const HomeCalls calls = SummarizeHomeCalls(calls_, LocalMidnightMs(util::NowUnixMs()), util::NowUnixMs());
  if (calls.latest && !calls.latest->thread_id.empty()) {
    host_.HomeOpenChat(calls.latest->thread_id);
  }
}

void HomeFeed::OpenMentions() {
  if (!summary_.mentions.thread_id.empty()) {
    host_.HomeOpenChat(summary_.mentions.thread_id); // opens at its oldest unread mention (G015)
  }
}

} // namespace pp::dude::present
