#pragma once

#include <functional>
#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * The phone's own call screen: CallKit on an iPhone with the default PIN (P020, CallSystemUi_Ios.mm), the
 * incoming-call notification on Android (P014, AndroidCallSystemUi). It rings full screen, on the lock screen
 * too, and answers / ends calls there. Null elsewhere (Available() is false): the app's own ring and
 * notifications do it all.
 *
 * Driven by CallSystemUiBridge on the UI thread; the callbacks arrive there too.
 */
class ICallSystemUi {
public:
  /**
   * The system call on the phone's call screen as the platform reports it (iOS: CallKit), for the audio owner's hint
   * (pp-cpp-comms AudioOwner::NoteSystemCall): one that is ended at once (a push's call the app rings itself, or too old
   * to ring), one shown and not answered, or one answered there (the call's own: the system gives it the session).
   * None: no system call is up any more.
   */
  enum class SystemCall { None, EndsAtOnce, ShownPending, CallsOwn };
  /**
   * The system call up, from the system screen's calls: one answered there (`own`) first, then one shown and not
   * answered (`shown`), then a push's call still being ended at once (`ending_at_once`).
   */
  static constexpr SystemCall SystemCallOf(const bool own, const bool shown, const bool ending_at_once) {
    if (own) {
      return SystemCall::CallsOwn;
    }
    if (shown) {
      return SystemCall::ShownPending;
    }
    return ending_at_once ? SystemCall::EndsAtOnce : SystemCall::None;
  }

  struct Callbacks {
    /** The user answered on the system screen; `call_id` empty: the push's call, its ring not known yet. */
    std::function<void(const std::string& call_id)> answer;
    /** The user ended (declined, hung up) on the system screen; the push's call: as for `answer`. */
    std::function<void(const std::string& call_id)> end;
    std::function<void(const std::string& call_id, bool muted)> set_muted;
    /** The system activated (true) or deactivated (false) the audio session of a call it owns. UI thread. */
    std::function<void(bool active)> audio_session;
    /**
     * The same, told at once on the platform's own thread (iOS: CallKit's queue, never the UI thread), before
     * `audio_session`: the audio session hears its activation while the UI thread may be waiting for it. Must not wait.
     */
    std::function<void(bool active)> audio_activation;
    /**
     * A call of the app's own is about to take the audio session (the answer, before it is fulfilled): the audio owner
     * sets the call's session settings, never activating. On the platform's own thread, like `audio_activation`; must not
     * wait.
     */
    std::function<void()> prepare_call_session;
    /** The system call up changed (SystemCall; None: it ended). UI thread; only on a change. */
    std::function<void(SystemCall call)> system_call;
    /** The push's call left the system screen without a ring found (timeout, reset, ended by us). */
    std::function<void()> pending_gone;
  };

  virtual ~ICallSystemUi() = default;

  /**
   * Rings can go here (Android: notifications allowed, the calls channel on; iPhone: the default PIN). Cheap: the platform may keep the
   * answer (asking costs calls into the OS, and the bridge asks every frame of a call) until RecheckAvailable.
   */
  virtual bool Available() const { return false; }
  /**
   * Ask the OS again at the next Available(): the user may have changed the settings meanwhile. The bridge calls it
   * for each new ring; the platform also does when the app comes back to the foreground.
   */
  virtual void RecheckAvailable() {}
  virtual void SetCallbacks(Callbacks callbacks) { (void)callbacks; }
  /**
   * A call push reached the phone and its call is on the system screen ("Incoming call"), waiting
   * for the app to find the ring it announced.
   */
  virtual bool HasPendingPushCall() const { return false; }
  /**
   * The app can find rings now (vault unlocked, messaging up). The push's call waits for its ring
   * unboundedly (up to an absolute cap) until this, then the usual short timeouts count from here.
   */
  virtual void NotifyMessagingReady() {}
  /**
   * Take the push's call off the system screen: no ring will match it (the app joined a call on its own, or its own
   * ring rings).
   */
  virtual void EndPendingPushCall() {}
  /**
   * `fn` runs (UI thread) whenever HasPendingPushCall() changes; the PIN screen words itself by it. The platform
   * keeps HasPendingPushCall() current by the same news, so reading it costs nothing.
   */
  virtual void SetPendingChangedHandler(std::function<void()> fn) { (void)fn; }
  /**
   * Ring `call_id` on the system screen. It fills in the push's pending call when there is one. `full_screen`: the
   * notification may raise the app (Android's full-screen intent) — only a call's first; posted again after the app
   * gave the ring back (the user left the app while it rang), it rings without raising the app.
   */
  virtual void ReportIncoming(const std::string& call_id, const std::string& caller_name, bool video,
                              bool full_screen) {
    (void)call_id;
    (void)caller_name;
    (void)video;
    (void)full_screen;
  }
  /**
   * `call_id` is over, or the app took it (answered there, or its own ring page rings it now): take it off the system
   * screen. Never reported back as the user's decline or end.
   */
  virtual void ReportEnded(const std::string& call_id) { (void)call_id; }
  /**
   * Diagnostics: the call the system screen shows reached `step` (`media_connected`, `first_audio`). iOS writes it
   * beside the push's, the answer's and the audio session's timing lines, on their clock; elsewhere nothing.
   */
  virtual void NoteCallStep(const char* step) { (void)step; }
  /**
   * `call_id`'s media connected (the call page's timer starts). iOS: a call answered on the call screen shows "{name} ·
   * Connecting…" there from the answer until this, then the name alone.
   */
  virtual void ReportMediaConnected(const std::string& call_id) { (void)call_id; }

  static ICallSystemUi& Instance();
  static void SetInstance(ICallSystemUi* ui);
};

} // namespace pp::dude::platform
