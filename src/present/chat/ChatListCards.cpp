#include "present/chat/ChatListCards.h"

#include "common/Utilities.h"
#include "config/SessionStore.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/RecoveryReminder.h"
#include "view/shell/DataModelHost.h"

#include <algorithm>
#include <utility>

namespace pp::dude::present {

ChatListCards::ChatListCards(ChatListCardsHost& host, ChatShellState& shell) : host_(host), shell_(shell) {
  redirectLogger("ChatController"); // its lines stay where they were before the cards were their own part
}

namespace {
int64_t UpdateCardNowMs(const UpdateCardPorts& ports) {
  return ports.now_ms ? ports.now_ms() : util::NowUnixMs();
}
} // namespace

bool ChatListCards::ReminderShows() {
  if (!host_.ProfileStore()) {
    return false;
  }
  const ProfilePreferences& prefs = host_.ProfileStore()->Snapshot().profile_prefs;
  RecoveryReminderInput in;
  in.registered = registered_;
  in.phrase_seen = prefs.recovery_phrase_seen;
  in.dismissals = prefs.recovery_reminder_dismissals;
  in.dismissed_ms = prefs.recovery_reminder_dismissed_ms;
  in.now_ms = util::NowUnixMs();
  // A linked (non-admin) device has no phrase to show; asked last because it reads the vault.
  in.can_view_phrase = true;
  if (!ShouldShowRecoveryReminder(in)) {
    return false;
  }
  if (!phrase_present_.has_value() && host_.Facade() != nullptr && host_.MessagingIsReady()) {
    phrase_present_ = host_.Parts().account->HasRecoveryPhrase(); // one vault read per session, yes or no
  }
  return phrase_present_.value_or(false);
}

void ChatListCards::SetAccountRegistered(const bool registered) {
  if (registered_ == registered) {
    return;
  }
  registered_ = registered;
  const bool shows = ReminderShows();
  if (shell_.recovery_reminder != shows) {
    shell_.recovery_reminder = shows;
    DataModelHost::Instance().Dirty("shell", "recovery_reminder");
  }
}

void ChatListCards::OnReminderLater() {
  if (!host_.ProfileStore()) {
    return;
  }
  ProfilePreferences prefs = host_.ProfileStore()->Snapshot().profile_prefs;
  prefs.recovery_reminder_dismissals = std::min(2, prefs.recovery_reminder_dismissals + 1);
  prefs.recovery_reminder_dismissed_ms = util::NowUnixMs();
  (void)host_.ProfileStore()->SaveProfilePrefs(prefs); // the prefs listener refreshes the card
}

void ChatListCards::BindUpdateCard(UpdateCardPorts ports) {
  ports_ = std::move(ports);
  state_for_.reset();
  RefreshUpdate();
}

bool ChatListCards::UpdateShows() {
  if (!host_.ProfileStore() || !ports_.advice || !ports_.machine_dir) {
    return false;
  }
  const std::optional<UpdateAdvice> advice = ports_.advice();
  // Everyone sees it, with an account or not (DEV/DESIGN-register-later.md § 5): an update must reach a new install.
  if (!advice) {
    return false;
  }
  if (advice->held) {
    return true; // the org's relay refuses this app (T14): up until the app is updated, "Later" or not
  }
  if (state_for_ != advice->latest_version) {
    state_ = UpdatePrefs::Read(ports_.machine_dir()); // once per announced version
    state_for_ = advice->latest_version;
  }
  return ShouldShowUpdateCard(advice->latest_version, state_, UpdateCardNowMs(ports_));
}

void ChatListCards::RefreshUpdate() {
  const bool shows = UpdateShows();
  const bool link = shows && !ports_.advice()->url.empty();
  const std::string note = shows ? UpdateServerNote(ports_.advice()->message) : std::string();
  const bool held = shows && ports_.advice()->held;
  if (shell_.update_card == shows && shell_.update_card_link == link && shell_.update_card_note == note &&
      shell_.update_card_held == held) {
    return;
  }
  shell_.update_card = shows;
  shell_.update_card_link = link;
  shell_.update_card_note_shown = !note.empty();
  shell_.update_card_note = note;
  shell_.update_card_held = held;
  DataModelHost::Instance().Dirty("shell", "update_card_held");
  DataModelHost::Instance().Dirty("shell", "update_card");
  DataModelHost::Instance().Dirty("shell", "update_card_link");
  DataModelHost::Instance().Dirty("shell", "update_card_note_shown");
  DataModelHost::Instance().Dirty("shell", "update_card_note");
}

void ChatListCards::OnUpdateOpen() {
  const std::optional<UpdateAdvice> advice = ports_.advice ? ports_.advice() : std::nullopt;
  if (advice && !advice->url.empty() && ports_.open_url) {
    ports_.open_url(advice->url);
  }
}

void ChatListCards::OnUpdateLater() {
  const std::optional<UpdateAdvice> advice = ports_.advice ? ports_.advice() : std::nullopt;
  if (!advice || advice->held || !ports_.machine_dir) {
    return; // a held card has no "Later" (T14)
  }
  const std::string dir = ports_.machine_dir();
  if (state_for_ != advice->latest_version) {
    state_ = UpdatePrefs::Read(dir);
    state_for_ = advice->latest_version;
  }
  state_ = UpdateCardAfterLater(advice->latest_version, state_, UpdateCardNowMs(ports_));
  if (!UpdatePrefs::Write(dir, state_)) {
    // No error text and no path: both carry the user's folder names. Write fails when machine.json cannot be read
    // (its other settings would be lost) as well as when it cannot be written; the card hides until the next start.
    log().warning
        << "update card: \"Later\" was not remembered (the device preferences file could not be read or written)";
  }
  RefreshUpdate();
}

} // namespace pp::dude::present
