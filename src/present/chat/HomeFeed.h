#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "present/ChatPresenter.h"
#include "present/HomeBrief.h"
#include "present/HomeToday.h"
#include "present/types/Names.h"
#include "view/ShellTypes.h"
#include "view/chat/ChatScreenState.h"
#include "view/chat/HomeEditDrag.h"
#include "view/shell/ShellNavigationPorts.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace pp::dude::present {

/** What Home needs from the chat screen (ChatController). UI thread. */
class HomeFeedHost {
public:
  virtual ~HomeFeedHost() = default;
  /** The profile's store; none before a profile is open. */
  virtual const SessionStore* ProfileStore() const = 0;
  virtual SessionStore* ProfileStore() = 0;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual bool MessagingIsReady() const = 0;
  virtual ShellChromeSnapshot ChromeSnapshot() const = 0;
  /** The chats list as the presenter holds it now. */
  virtual const ChatListScreen& HomeChatList() const = 0;
  /** A reader of the newest `limit` calls, to run on a worker; none when calls are not wired. */
  virtual std::function<std::vector<call_queries::RecentCall>()> HomeRecentCallsReader(size_t limit) = 0;
  /** The chat page's width in dp; none while it has no document. */
  virtual std::optional<float> HomePageWidthDp() const = 0;
  /** Opens a chat (a widget's tap). By value: the id may live in a list the opening rebuilds (B161). */
  virtual void HomeOpenChat(std::string thread_id) = 0;
  /** A new chat with a contact, as the contact page's Message starts it. */
  virtual void HomeMessageContact(const std::string& contact_id) = 0;
  /** A link from our own brief feed: no open-link confirm. */
  virtual void HomeOpenTrustedUrl(const std::string& url) = 0;
  /** The briefs in the AI chat (the "articles" suggestion). */
  virtual void HomeAskBriefs() = 0;
  virtual void HomeToast(const std::string& text) = 0;
  /** Opens `spec` as a modal sheet; `closed` runs when it goes. The layer id, or -1. */
  virtual int HomeOpenSheet(const PaneSpec& spec, std::function<void()> closed) = 0;
};

/**
 * The phone Home page's widgets (DESIGN-pp-ui 8.16): today's date, Recent chats, Mentions, New people, Favorites,
 * Calls and Today's briefs, and Edit Home (which widgets show, in which order). It reads the chats list, the profile
 * preferences, the newest calls and the briefs cache, and is the only writer of the shell's home_* fields.
 *
 * UI thread.
 */
class HomeFeed : public Module {
public:
  HomeFeed(HomeFeedHost& host, ChatShellState& shell);

  /** The widgets' data from the chats list (Recent chats, Mentions, New people, Favorites). */
  void ApplyToday(const ChatListScreen& list);
  /** Which widgets show and in which order, the calls' and briefs' lines, and Edit Home's rows. */
  void ApplyWidgets();
  /** Sizes the 关注联系人 avatars from the window width (four across the card); dirties them when they change. */
  void SyncFavoriteSize();
  /** Phones, Home shown, Calls kept: reads the newest calls on a worker and draws the Calls widget. */
  void RefreshCalls();
  /**
   * Phones, Home shown: reads the profile's briefs cache once and, when it is over a day old (or for another
   * language), fetches the article feed again on a worker (DESIGN-pp-ui 8.16).
   */
  void RefreshBrief();
  /** The profile preferences changed (a contact starred, Edit Home): the widgets are drawn again. */
  void OnPrefsChanged();
  /** The article feed of the UI language ("cn" / "en"). */
  static std::string BriefFeed();

  // --- taps on the widgets ------------------------------------------------------------------------
  /** A headline: its article (our own feed, no confirm); with no link, the feed in the AI chat. */
  void OpenBrief(int index);
  /** The "New people" line: the first chat with unread messages from someone who is not a contact. */
  void OpenNewPeople();
  /** A favourite's avatar: their newest chat, or (none yet) a new one as the contact page's Message starts. */
  void OpenFavorite(int index);
  /** The Calls widget: the chat of the newest call. */
  void OpenCalls();
  /** The Mentions widget: the chat, at its oldest unread mention. */
  void OpenMentions();

  // --- Edit Home ----------------------------------------------------------------------------------
  /** The Home widgets on and off Home; Home's "Edit" and Me → Appearance. */
  void OpenEdit();
  /** The widgets the user keeps on Home and their order (profile preferences; device-only). */
  HomeWidgetLayout Layout() const;
  /** Saves an Edit Home change, redraws Home, and reads / fetches what a widget put back needs. */
  void SaveLayout(const HomeWidgetLayout& layout);
  void RemoveWidget(const std::string& id) { SaveLayout(RemoveHomeWidget(Layout(), id)); }
  void AddWidget(const std::string& id) { SaveLayout(AddHomeWidget(Layout(), id)); }
  /**
   * The drag handles: a press on `id`'s handle lifts its row; while the finger moves the row takes the place of the
   * row nearest the finger (the list redraws in that order); let go, the order is saved.
   */
  void OnEditDragStart(const std::string& id);
  /** The held widget's slot (none: no drag), and its move to `slot`. */
  std::optional<size_t> EditHeldSlot() const;
  void OnEditMove(size_t slot);
  void OnEditDragEnd();
  /** The held row on the page (the shell model binds it). */
  ::pp::dude::view::HomeEditDrag& EditDrag() { return edit_; }

private:
  /** Favorites: starred contacts (the star order) then recent chats with contacts; a starred one is looked up here. */
  void ApplyFavorites(const std::vector<ChatSessionRow>& rows);
  /** Edit Home's rows from `layout` (the drag's working order while a handle is held). */
  void ApplyEditRows(const HomeWidgetLayout& layout);

  HomeFeedHost& host_;
  ChatShellState& shell_;
  // The last unread summary and the favourites as drawn.
  HomeTodaySummary summary_;
  std::vector<HomeFavorite> favorites_;
  /** The newest calls as last read (RefreshCalls), and whether a read is running. */
  std::vector<call_queries::RecentCall> calls_;
  bool calls_reading_ = false;
  bool calls_again_ = false; // asked again while a read ran: read once more when it ends
  /** The order being dragged in Edit Home (saved when the handle is let go); none while no handle is held. */
  std::optional<HomeWidgetLayout> edit_drag_;
  std::string edit_drag_id_;
  /** The held row on the page: it follows the finger, the rows it passes slide, it settles on release. */
  ::pp::dude::view::HomeEditDrag edit_;
  int edit_layer_ = -1; // the Edit Home sheet while it is open
  // Today's briefs.
  HomeBriefCache brief_;
  std::string brief_dir_; // the profile directory the cache was read from
  bool brief_fetching_ = false;
  int64_t brief_failed_ms_ = 0; // the last fetch that failed (util::MonotonicNowMs); 0 none
};

} // namespace pp::dude::present
