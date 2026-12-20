#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/PinPromptPorts.h"
#include "present/settings/SettingsHost.h"
#include "platform/PlatformShare.h"
#include "present/UnlockEnsurePorts.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/settings/LinkDeviceModel.h"
#include "view/settings/RecoveryPhraseModel.h"
#include "view/settings/SecurityModel.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::present {

/**
 * Me → Security and Storage's destructive actions: change the PIN, link a new device, clear old undelivered messages, forget tool permissions, reset the profile
 * or the chats. Each asks first; the PIN-guarded ones unlock first. The PIN itself is asked on the PIN gate
 * (PinPromptPorts: its number pad for a digit PIN, DEV/PLAN-pin-gate-redesign.md B2), never in a field of this page.
 *
 * UI thread.
 */
class SettingsSecurityActions {
public:
  /** Hides the phrase; also voids a reveal still being checked. */
  void HideRecoveryPhrase();
  /** Me → Security → Show recovery phrase: the PIN again (unless the app default), then the page opens covered. */
  void ShowRecoveryPhrase();
  /** The grid's one tap: all 24 words come into the view at once. */
  void RevealRecoveryWords();
  SettingsSecurityActions(SettingsHost& host, const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                          const UnlockEnsurePorts& unlock, const PinPromptPorts& pin_prompt);
  ~SettingsSecurityActions();
  SettingsSecurityActions(const SettingsSecurityActions&) = delete;
  SettingsSecurityActions& operator=(const SettingsSecurityActions&) = delete;

  /** A camera may have come or gone: "Scan" on the link page follows the machine's cameras. */
  void RefreshLinkCanScan();
  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  /** A reveal still being checked (the PIN is being verified) is void: it opens nothing when it finishes. */
  void VoidPendingReveal() { ++recovery_shown_count_; }
  /** The recovery phrase is on screen now (shown, not yet hidden). */
  bool RecoveryPhraseShown() const { return recovery_.shown(); }
  /** Tests: a short auto-hide time, set before the page opens. */
  void SetRecoveryShownMsForTest(const int64_t ms) { recovery_shown_ms_ = ms; }
  /** Tests: the words are held, not bound, until the reveal (the private copy). */
  size_t RecoverySecretCountForTest() const { return recovery_.held_count(); }
  /** The words bound into the view now, in order (tests; the words are empty while the grid is covered). */
  std::vector<std::string> RecoveryWordsForTest() const { return recovery_.bound_words(); }
  /**
   * Me → Security → Link a new device (multi-device M027): the new device's code, read by the camera (`scan`) or from
   * the clipboard; with an own PIN the PIN comes first, on the PIN gate (plan #21 ⑧). Then the person checks that the
   * new device shows the same 4 digits — only then is the account's seed sealed to it — and the reply is shown as a QR
   * code (and text to copy) for the new device.
   */
  void LinkDevice(bool scan);
  /** The reply is on the page (set by the sealing only), with its QR code. */
  bool LinkReplyShown() const { return link_.reply_shown(); }
  bool LinkCanScanForTest() const { return link_.can_scan(); }
  /** The reply's QR code (SVG content) while it is shown, else "". */
  std::string LinkReplyQrForTest() const { return link_.reply_qr(); }
  /** Drops the reply and re-reads the page's lines (on opening and on leaving the page, and its "Done"). */
  void ClearLinkReply();
  /** A tap on the reply code: full screen. */
  void OpenLinkReplyQr();
  /**
   * Me → Security → Change PIN: the PIN gate's three steps (current, new, again), then the engine's change. On the app
   * default PIN the current-PIN step is skipped (that PIN is public): new, again.
   */
  void ChangePin();
  /** Me → Security → Remove PIN: the current PIN on the gate, then the vault goes back to the app default PIN. */
  void RemovePin();
  /**
   * Me → Security → "Unlock with Face ID" switch (at-rest A014): on asks for the PIN on the gate first (the engine
   * seals the DEK with it, off the UI thread), then "Turned on"; off needs no PIN.
   */
  void ToggleBiometric();
  /** P012: immediately saves only the screen-protection profile preference. */
  void ToggleScreenProtection();
  /** Me → Storage → Reset my profile: its confirm (with the checkbox), then PerformResetProfile. */
  void ResetProfile();

private:
  /** The PIN opens the vault again (on a worker); `done` on the UI thread. */
  void CheckPin(const SecretText& pin, std::function<void(Roe<void>)> done);
  /**
   * Saves the PIN mode and kind for `new_pin`, turns Face / fingerprint unlock off (its sealed DEK is only for a custom
   * PIN) when the PIN became the default, and tells the app.
   */
  Roe<void> RecordPinChanged(const SecretText& new_pin, bool to_default);
  /** The new device's code, read now (after the PIN): from the camera or the clipboard. */
  void ReadLinkOffer(bool scan);
  /** The digits of `offer` (a worker), then the person's check against the new device's. */
  void CheckLinkCode(std::string offer);
  /** The digits matched: the reply sealed (a worker) and shown. */
  void SealLinkReply(std::string offer, std::string digits);
  /** The reply's "Can't scan?" (and Send where no share sheet): the reply to the clipboard (safe: only the new device opens it). */
  void CopyLinkReply();
  void SendLinkReply(ShareAnchor anchor);
  /** The page's lead and validity lines, with the link's window in minutes (kLinkWindowMs). */
  void SetTransferLabels();
  bool CanScanLink() const;
  /** A link step failed: its words (LinkErrorText), else the error's own. */
  void ReportLinkFailure(const Error& error);
  /** (Re)starts the auto-hide: a newer showing or a hide voids the one before. */
  void ScheduleRecoveryAutoHide();

  /** Me → Security → Save a copy of my account: the sealed account state to a file the user picks (M023). */
  void SaveAccountCopy();
  void ClearUndeliveredOlderThan();
  void ResetToolPermissions();
  void PerformResetProfile();
  /** On the account's device list, not its main device, not signed out: the reset confirm adds a note. */
  bool ThisDeviceIsLinkedNotMain() const;
  void ResetChats();
  void PerformResetChats();
  /** Runs `then` once the vault is open (asks for the PIN when it is not); reports why not otherwise. */
  void EnsureUnlocked(const std::string& not_ready_message, std::function<void()> then);

  SettingsHost& host_;
  const SettingsCommands& commands_;
  const ShellFeedbackPorts& feedback_;
  const UnlockEnsurePorts& unlock_;
  const PinPromptPorts& pin_prompt_;

  /** Me → Security and Storage's buttons. */
  SecurityModel buttons_;
  /** Link a new device's page: the reply code and its lines (the reply's text below is never bound: B166). */
  LinkDeviceModel link_;
  /** The recovery phrase's cards, covered until the one tap; cleared when the page closes. */
  RecoveryPhraseModel recovery_;
  /**
   * Bumped on every reveal, hide and trip to the background: a pending auto-hide, or a reveal whose PIN was still
   * being checked, only acts on the showing it was set for.
   */
  uint64_t recovery_shown_count_ = 0;
  /** Hides the recovery phrase when the app goes to the background (UI thread, SDL's event). */
  uint64_t background_listener_ = 0;
  /** How long the page stays up (covered, or from the reveal). */
  static constexpr int64_t kRecoveryPhraseShownMs = 2 * 60 * 1000;
  int64_t recovery_shown_ms_ = kRecoveryPhraseShownMs;

  /** The sealed reply as text while it is shown (copy and send only, never bound: B166). */
  std::string link_reply_text_;
  /** Bumped by ClearLinkReply: a check or seal still running for an older visit shows nothing. */
  uint64_t link_request_ = 0;
};

} // namespace pp::dude::present
