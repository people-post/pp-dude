// CallKit + PushKit: the phone's own call screen for incoming calls with the default PIN (P020; builds
// with PP_BROWSER_IOS_CALLKIT).
//
// A VoIP push (`type: call_wake`, sent by the relay for an urgent send to a phone that bound its
// VoIP token) puts "Incoming call" on the CallKit screen at once — iOS requires it for every VoIP
// push, whatever the app can do with it — and wakes the app to sync; the app then fills that call
// in with the first ring it finds (CallSystemUiBridge → ReportIncoming). A push too old to ring
// (its `sent_at`, P017) is reported and ended at once. Built with MRC: objects kept for the process
// are never released.

#include "platform/IosCallSystemUi.h"

#include "platform/CallKitDiagnostics.h"
#include "platform/CallPushAge.h"
#include "platform/CallSystemUi.h"
#include "common/Diag.h"
#include "core/types/IPushDeviceRegistrar.h"
#include "common/Logger.h"
#include "common/Utilities.h"
#include "core/runtime/BackgroundSyncScheduler.h"

#import <AVFoundation/AVFoundation.h>
#import <CallKit/CallKit.h>
#import <Foundation/Foundation.h>
#import <PushKit/PushKit.h>
#import <UIKit/UIKit.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

/**
 * With the app unlocked, the push's call waits this long for its ring (counted from the push, or from the
 * unlock when that came later); answered, this long from the answer.
 */
constexpr double kPendingRingSec = 20;
constexpr double kPendingAnsweredSec = 45;
/**
 * Locked, no ring can be found (the invite is end-to-end encrypted): an unanswered call waits as long as
 * an invite lives, an answered one until the unlock. Never longer than kPendingMaxSec from the push.
 */
constexpr double kPendingLockedRingSec = 75;
constexpr double kPendingMaxSec = 180;
/** An answered push's call still without its ring this long after the answer, on a locked phone: "Unlock to connect". */
constexpr double kUnlockLineAfterSec = 4;

std::mutex g_voip_token_mu;
std::string g_voip_token;

NSString* ToNs(const std::string& s) {
  return [NSString stringWithUTF8String:s.c_str()];
}

std::string HexOf(NSData* data) {
  static const char* kHex = "0123456789abcdef";
  const auto* bytes = static_cast<const unsigned char*>(data.bytes);
  std::string hex;
  hex.reserve(data.length * 2);
  for (NSUInteger i = 0; i < data.length; ++i) {
    hex.push_back(kHex[(bytes[i] >> 4) & 0xF]);
    hex.push_back(kHex[bytes[i] & 0xF]);
  }
  return hex;
}

/** Words for the push's call before its caller is known (the bundle's Localizable.strings). */
NSString* UnknownCallerName() {
  return [[NSBundle mainBundle] localizedStringForKey:@"CALL_INCOMING_TITLE" value:@"Incoming call" table:nil];
}

/**
 * The caller's line on the call screen while an answered call is not connected yet: `name` then the state, so a
 * shortened line still says who calls (the bundle's Localizable.strings, as UnknownCallerName).
 */
NSString* ConnectingLine(NSString* name, const bool unlock) {
  NSString* format = unlock ? [[NSBundle mainBundle] localizedStringForKey:@"CALLKIT_UNLOCK_TO_CONNECT"
                                                                     value:@"%@ · Unlock to connect"
                                                                     table:nil]
                            : [[NSBundle mainBundle] localizedStringForKey:@"CALLKIT_CONNECTING"
                                                                     value:@"%@ · Connecting…"
                                                                     table:nil];
  // Not a format string: the bundle's words are read as text, the name goes in at "%@" (a name may hold a "%").
  return [format stringByReplacingOccurrencesOfString:@"%@" withString:name];
}

/** The phone's protected data can't be read: it is locked (AfterFirstUnlock items may still be, once unlocked since boot). */
bool PhoneLocked() {
  return ![UIApplication sharedApplication].isProtectedDataAvailable;
}

void Note(const logging::ShareWord what, const double wait_sec = -1) {
  logging::DiagLine line("call.system");
  line.Add("what", what);
  if (wait_sec >= 0) {
    line.Add("ms", std::chrono::milliseconds(static_cast<int64_t>(wait_sec * 1000)));
  }
  line.Emit();
}

/** A push event; `age_ms` when the relay said when it sent the push (P017). */
void NotePush(const logging::ShareWord what, const CallPushAge& age) {
  logging::DiagLine line("call.system");
  line.Add("what", what);
  if (age.known) {
    line.Add("age_ms", age.age_ms);
  }
  line.Emit();
}

double UptimeSec() {
  return [NSProcessInfo processInfo].systemUptime;
}

/**
 * B233 diagnostics (written wherever the staging origin is compiled in, today every iOS build; CallKitDiagnosticsEnabled):
 * one line in the developer log with the process's monotonic clock in ms, and `since_ms` from an earlier reading when
 * there is one. Timestamps and flags of our own call provider only; the line leaves the device only through the user's
 * own "send logs".
 */
void CallKitDiag(const char* what, const double since_sec = -1, const char* reason = nullptr) {
  if (!CallKitDiagnosticsEnabled()) {
    return;
  }
  static logging::Logger log = logging::getLogger("Platform.CallKit");
  std::ostringstream line;
  line << "callkit " << what << " t_ms=" << static_cast<int64_t>(UptimeSec() * 1000);
  if (since_sec >= 0) {
    line << " since_ms=" << static_cast<int64_t>((UptimeSec() - since_sec) * 1000);
  }
  if (reason != nullptr) {
    line << " reason=" << reason;
  }
  log.info << line.str();
}

/** The push's `sent_at` (the relay's send time, Unix ms) when it is a JSON number; else none (an older relay). */
std::optional<double> SentAtOf(NSDictionary* payload) {
  id raw = payload[@"sent_at"];
  if (raw == nil || ![raw isKindOfClass:[NSNumber class]]) {
    return std::nullopt;
  }
  // A JSON true / false arrives as an NSNumber too: not a time.
  if (CFGetTypeID((__bridge CFTypeRef)raw) == CFBooleanGetTypeID()) {
    return std::nullopt;
  }
  return [(NSNumber*)raw doubleValue]; // JudgeCallPushAge checks it is finite and plausible
}

/** The call screen's template icon (the app's mark, monochrome with alpha) from the bundle; nil when missing. */
NSData* CallKitIconData() {
  NSString* path = [[NSBundle mainBundle] pathForResource:@"CallKitIcon" ofType:@"png"];
  return path != nil ? [NSData dataWithContentsOfFile:path] : nil;
}

/**
 * Main thread only (the app's UI thread, PushKit's delegate queue), but for OnAudioActivation. CallKit's delegate runs
 * on a queue of its own (callkit_queue_): the audio owner may wait on the main thread for CallKit's didActivate, which
 * that queue then still delivers; every delegate callback but the activation hops to main without waiting (no
 * dispatch_sync: an answer's fulfill is what lets CallKit activate).
 */
class IosCallSystemUi final : public ICallSystemUi {
public:
  void Start(id<CXProviderDelegate> delegate) {
    CXProviderConfiguration* config = [[CXProviderConfiguration alloc] init];
    config.supportsVideo = YES;
    config.maximumCallGroups = 1;
    config.maximumCallsPerCallGroup = 1;
    config.supportedHandleTypes = [NSSet setWithObject:@(CXHandleTypeGeneric)];
    // Calls stay out of the phone's recents (and its iCloud call history).
    config.includesCallsInRecents = NO;
    if (NSData* icon = CallKitIconData(); icon != nil) {
      config.iconTemplateImageData = icon; // the app's mark on the call screen's button to open the app
    }
    config_ = config;
    delegate_ = delegate;
    // Not the main queue: see the class comment.
    callkit_queue_ = dispatch_queue_create("org.peoplepost.callkit", DISPATCH_QUEUE_SERIAL);
    provider_ = NewProvider();
  }

  /** Whether `provider` is the one the app reports to now (a replaced one may still call its delegate once). */
  bool IsCurrent(CXProvider* provider) const { return provider == provider_; }

  /** A custom PIN rings by alert (P019): the background has no key there. */
  bool Available() const override { return provider_ != nil && IPushDeviceRegistrar::VoipPushWanted(); }
  void SetCallbacks(Callbacks callbacks) override {
    {
      std::lock_guard lock(activation_mu_);
      audio_activation_ = callbacks.audio_activation; // read on CallKit's queue
    }
    callbacks_ = std::move(callbacks);
  }
  bool HasPendingPushCall() const override { return pending_ != nil; }
  void SetPendingChangedHandler(std::function<void()> fn) override { pending_changed_ = std::move(fn); }

  void EndPendingPushCall() override {
    if (pending_ == nil) {
      return;
    }
    [provider_ reportCallWithUUID:pending_ endedAtDate:nil reason:CXCallEndedReasonAnsweredElsewhere];
    ClearPending();
  }

  void NotifyMessagingReady() override {
    app_ready_ = true;
    if (pending_ != nil) {
      RearmPending();
      if (pending_answered_) {
        ShowLine(pending_, ConnectingLine(UnknownCallerName(), false));
      }
    }
  }

  void ReportIncoming(const std::string& call_id, const std::string& caller_name, const bool video,
                      const bool /*full_screen*/) override {
    names_[call_id] = caller_name;
    CXCallUpdate* update = Update(caller_name, video);
    if (auto it = calls_.find(call_id); it != calls_.end()) {
      if (connecting_.count(call_id) > 0) {
        update.localizedCallerName = ConnectingLine(update.localizedCallerName, false);
      }
      [provider_ reportCallWithUUID:it->second updated:update];
      return;
    }
    if (pending_ != nil) {
      // The push's call is this ring: it takes the caller's name (and pending_'s retain).
      CallKitDiag("ring_found", pending_since_, pending_answered_ ? "answered" : "ringing");
      NSUUID* uuid = pending_;
      if (pending_answered_) {
        answered_.insert(call_id); // answered on the system screen before its ring was known
        connecting_.insert(call_id);
        update.localizedCallerName = ConnectingLine(update.localizedCallerName, false);
      }
      pending_ = nil;
      pending_answered_ = false;
      ++pending_generation_;
      calls_[call_id] = uuid;
      NotifyPendingChanged();
      [provider_ reportCallWithUUID:uuid updated:update];
      NoteSystemCall();
      return;
    }
    CallKitDiag("ring_reported"); // a ring with no push's call before it
    NSUUID* uuid = [[NSUUID alloc] init];
    calls_[call_id] = uuid;
    NoteSystemCall();
    const std::string reported = call_id;
    [provider_ reportNewIncomingCallWithUUID:uuid
                                      update:update
                                  completion:^(NSError* error) {
                                    // CallKit's queue: the calls are the main thread's.
                                    if (error == nil) {
                                      return;
                                    }
                                    // Do Not Disturb, a blocked number, a call already up…
                                    NSLog(@"CallKit: incoming call not shown: %@", error);
                                    dispatch_async(dispatch_get_main_queue(), ^{
                                      Forget(reported);
                                    });
                                  }];
  }

  void ReportEnded(const std::string& call_id) override {
    auto it = calls_.find(call_id);
    if (it == calls_.end()) {
      return;
    }
    [provider_ reportCallWithUUID:it->second endedAtDate:nil reason:CXCallEndedReasonRemoteEnded];
    Forget(call_id);
  }

  /** `since_ms` from the answer on this screen; none when the call was not answered here. */
  void NoteCallStep(const char* step) override { CallKitDiag(step, answered_at_); }

  /** The call's line goes back to the caller's name alone. */
  void ReportMediaConnected(const std::string& call_id) override {
    auto it = calls_.find(call_id);
    if (it == calls_.end() || connecting_.erase(call_id) == 0) {
      return;
    }
    ShowLine(it->second, CallerName(call_id));
  }

  // --- the push ------------------------------------------------------------------------------

  /** The app is open, unlocked and on screen: it rings a call itself (the push's call need not stay up). */
  bool AppRingsItself() const {
    return app_ready_ && [UIApplication sharedApplication].applicationState == UIApplicationStateActive;
  }

  /**
   * A VoIP push: "Incoming call" on the CallKit screen now (iOS requires a call for every VoIP push), then wake the
   * app. The first ring found fills the push's call in.
   * With the app open and unlocked it rings the call itself (the invite also comes over the live link): the push's
   * call is reported, as iOS requires, and ended at once, so the system screen does not cover the app's own ring.
   * A push too old to ring (`age`, P017: iOS held it on the phone while the caller gave up) is reported and ended at
   * once as unanswered: no pending call, no ring; the app still syncs (the caller's history of the call).
   */
  void OnCallPush(const CallPushAge& age, void (^completion)(void)) {
    NSUUID* uuid = [[NSUUID alloc] init];
    const bool stale = age.stale;
    const bool app_rings = !stale && AppRingsItself();
    const bool busy = app_rings || pending_ != nil || !calls_.empty();
    if (stale) {
      NotePush("push_stale", age);
    } else if (app_rings) {
      NotePush("push_in_app", age);
    } else if (app_ready_) {
      NotePush("push", age);
    } else {
      NotePush("push_locked", age);
    }
    const double reported_at = UptimeSec();
    CallKitDiag(stale ? "push_call_reported_stale" : (app_rings ? "shadow_call_reported" : "push_call_reported"));
    const bool ends_at_once = stale || busy;
    if (ends_at_once) {
      ++ending_at_once_; // until its completion has ended it (or it was not shown)
    }
    [provider_
        reportNewIncomingCallWithUUID:uuid
                               update:Update({}, false)
                           completion:^(NSError* error) {
                             // CallKit's queue: the push's call is the main thread's (and its state below).
                             dispatch_async(dispatch_get_main_queue(), ^{
                               if (error != nil) {
                                 NSLog(@"CallKit: push call not shown: %@", error);
                                 if (pending_ != nil && [pending_ isEqual:uuid]) {
                                   ClearPending();
                                 }
                               }
                               if ((stale || busy) && error == nil) {
                                 // Too old to ring, the app rings the call itself, or a call is
                                 // already on the screen (an earlier push, the ring itself): this
                                 // push's call goes at once.
                                 CXCallEndedReason reason = CXCallEndedReasonFailed;
                                 if (stale) {
                                   reason = CXCallEndedReasonUnanswered;
                                 } else if (app_rings) {
                                   reason = CXCallEndedReasonAnsweredElsewhere;
                                 }
                                 [provider_ reportCallWithUUID:uuid endedAtDate:nil reason:reason];
                                 CallKitDiag("shadow_call_ended", reported_at,
                                             stale ? "unanswered" : (app_rings ? "answered_elsewhere" : "failed"));
                               }
                               if (ends_at_once) {
                                 --ending_at_once_;
                                 NoteSystemCall();
                               }
                               [uuid release];
                               if (completion) {
                                 completion();
                               }
                             });
                           }];
    if (!stale && !busy) {
      pending_ = [uuid retain];
      pending_since_ = UptimeSec();
      pending_answered_ = false;
      RearmPending();
      NotifyPendingChanged();
    }
    NoteSystemCall();
    BackgroundSyncScheduler::Instance().RequestUrgentWakeSync();
  }

  // --- CXProviderDelegate ----------------------------------------------------------------------

  /**
   * The system reset the provider: every call it held has ended on the system's side, and the app forgets them (the
   * push's call's own handlers first, then the audio owner's hint, NoteSystemCall). Then the provider is replaced.
   * After the phone's call service restarts, a provider made before it can stay without a call source of its own
   * there: its reports reach the service but are not taken as this app's, and the system ends the app at its next
   * VoIP push for "failing to post" the call it did post. A new provider registers anew; the same delegate and queue
   * serve it. The old one says nothing more, so a deactivation of the call audio it had activated is told here
   * (ReplaceProvider).
   */
  void OnReset() {
    const size_t calls = calls_.size() + (pending_ != nil ? 1 : 0);
    for (auto& entry : calls_) {
      [entry.second release];
    }
    calls_.clear();
    answered_.clear();
    names_.clear();
    connecting_.clear();
    ClearPending();
    NoteSystemCall();
    logging::DiagLine("call.system").Add("what", "provider_reset").Add("calls", static_cast<int64_t>(calls)).Emit();
    CallKitDiag("provider_reset");
    ReplaceProvider();
  }

  void OnAnswer(CXAnswerCallAction* action) {
    // CallKit activates the session after this: the audio owner shapes it for the call first (never activating, and
    // nothing when a call already holds it): in pp-cpp-comms only the audio owner reshapes the shared session.
    if (callbacks_.prepare_call_session) {
      callbacks_.prepare_call_session();
    }
    answered_at_ = UptimeSec();
    const bool push_call = pending_ != nil && [action.callUUID isEqual:pending_];
    // From the push for the push's call (its ring not found yet); a ring already found says nothing of when it came.
    CallKitDiag("answer", push_call ? pending_since_ : -1, push_call ? "push_call" : "ring");
    if (push_call) {
      pending_answered_ = true;
      ShowLine(pending_, ConnectingLine(UnknownCallerName(), false));
      if (!app_ready_) {
        CheckUnlockLater();
      }
      RearmPending();
      NoteSystemCall();                       // the call's own before the accept: the system gives it the session
      Call(callbacks_.answer, std::string()); // empty: the push's call, its ring not known yet
    } else if (const std::string call_id = IdOf(action.callUUID); !call_id.empty()) {
      answered_.insert(call_id);
      connecting_.insert(call_id);
      ShowLine(action.callUUID, ConnectingLine(CallerName(call_id), false));
      NoteSystemCall();
      Call(callbacks_.answer, call_id);
    }
    [action fulfill];
  }

  void OnEnd(CXEndCallAction* action) {
    if (pending_ != nil && [action.callUUID isEqual:pending_]) {
      ClearPending(); // gone first (its choices with it), then the decline: kept for the ring
      Call(callbacks_.end, std::string());
    } else if (const std::string call_id = IdOf(action.callUUID); !call_id.empty()) {
      Forget(call_id);
      Call(callbacks_.end, call_id);
    }
    [action fulfill];
  }

  void OnAudioSession(const bool active) {
    if (callbacks_.audio_session) {
      callbacks_.audio_session(active);
    }
  }

  /** CallKit's queue: the audio session hears it now, while the main thread may be waiting for it. */
  void OnAudioActivation(const bool active) {
    std::lock_guard lock(activation_mu_);
    audio_active_ = active;
    if (audio_activation_) {
      audio_activation_(active);
    }
  }

  /**
   * CallKit's queue, after a replaced provider: its didDeactivate will not come, so a call audio session it had
   * activated is told deactivated as that callback would (here, then on main). Ahead, on the queue, of any activation
   * for a call the new provider reports.
   */
  void DeactivateAfterReplace() {
    {
      std::lock_guard lock(activation_mu_);
      if (!audio_active_) {
        return;
      }
      audio_active_ = false;
      if (audio_activation_) {
        audio_activation_(false);
      }
    }
    dispatch_async(dispatch_get_main_queue(), ^{
      OnAudioSession(false);
    });
  }

  void OnSetMuted(CXSetMutedCallAction* action) {
    if (const std::string call_id = IdOf(action.callUUID); !call_id.empty() && callbacks_.set_muted) {
      callbacks_.set_muted(call_id, action.muted ? true : false);
    }
    [action fulfill];
  }

private:
  /** A provider with the app's configuration, its delegate on CallKit's queue (retained by the caller). */
  CXProvider* NewProvider() {
    CXProvider* provider = [[CXProvider alloc] initWithConfiguration:config_];
    [provider setDelegate:delegate_ queue:callkit_queue_];
    return provider;
  }

  /**
   * The old provider goes first (it says nothing more to the delegate; IsCurrent guards what it already queued), then
   * the new one registers: never two of the app's at once. Everything that reports runs on the main thread, so nothing
   * meets the gap.
   */
  void ReplaceProvider() {
    [provider_ setDelegate:nil queue:nil];
    [provider_ invalidate];
    [provider_ release];
    provider_ = NewProvider();
    dispatch_async(callkit_queue_, ^{
      DeactivateAfterReplace();
    });
    CallKitDiag("provider_replaced");
  }

  static CXCallUpdate* Update(const std::string& caller_name, const bool video) {
    CXCallUpdate* update = [[[CXCallUpdate alloc] init] autorelease];
    // No identity in the system's call records: a generic handle, the name only on screen.
    update.remoteHandle = [[[CXHandle alloc] initWithType:CXHandleTypeGeneric value:@"pp"] autorelease];
    update.localizedCallerName = caller_name.empty() ? UnknownCallerName() : ToNs(caller_name);
    update.hasVideo = video ? YES : NO;
    update.supportsHolding = NO;
    update.supportsGrouping = NO;
    update.supportsUngrouping = NO;
    update.supportsDTMF = NO;
    return update;
  }

  static void Call(const std::function<void(const std::string&)>& fn, const std::string& call_id) {
    if (fn) {
      fn(call_id);
    }
  }

  std::string IdOf(NSUUID* uuid) const {
    for (const auto& entry : calls_) {
      if ([entry.second isEqual:uuid]) {
        return entry.first;
      }
    }
    return {};
  }

  void Forget(const std::string& call_id) {
    if (auto it = calls_.find(call_id); it != calls_.end()) {
      [it->second release];
      calls_.erase(it);
    }
    answered_.erase(call_id);
    names_.erase(call_id);
    connecting_.erase(call_id);
    NoteSystemCall();
  }

  /** The caller's name as the call screen shows it (reported with the ring). */
  NSString* CallerName(const std::string& call_id) const {
    auto it = names_.find(call_id);
    return it == names_.end() || it->second.empty() ? UnknownCallerName() : ToNs(it->second);
  }

  /** The call's line on the call screen, alone (nothing else of the call changes). */
  void ShowLine(NSUUID* uuid, NSString* line) {
    CXCallUpdate* update = [[[CXCallUpdate alloc] init] autorelease];
    update.localizedCallerName = line;
    [provider_ reportCallWithUUID:uuid updated:update];
  }

  /**
   * The push's call was answered before rings can be found. Most often the profile opens in the background in a moment;
   * on a phone locked since it started it cannot until the person unlocks it. Still waiting a little later, on a locked
   * phone, the line says so.
   */
  void CheckUnlockLater() {
    const uint64_t check = ++unlock_check_;
    dispatch_after(
        dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(kUnlockLineAfterSec * NSEC_PER_SEC)),
        dispatch_get_main_queue(), ^{
          if (check != unlock_check_ || pending_ == nil || !pending_answered_ || app_ready_ || !PhoneLocked()) {
            return;
          }
          ShowLine(pending_, ConnectingLine(UnknownCallerName(), true));
          CallKitDiag("unlock_line", answered_at_);
        });
  }

  /** The system call up now, from what is on the system screen: the call's own first, then one shown, then a push's. */
  SystemCall CurrentSystemCall() const {
    return SystemCallOf(!answered_.empty() || (pending_ != nil && pending_answered_),
                        !calls_.empty() || pending_ != nil, ending_at_once_ > 0);
  }

  /** Tells the audio owner's hint (Callbacks::system_call) when the system call up changed. */
  void NoteSystemCall() {
    const SystemCall now = CurrentSystemCall();
    if (now == noted_system_call_) {
      return;
    }
    noted_system_call_ = now;
    if (callbacks_.system_call) {
      callbacks_.system_call(now);
    }
  }

  void ClearPending() {
    const bool had = pending_ != nil;
    [pending_ release];
    pending_ = nil;
    pending_answered_ = false;
    ++pending_generation_;
    if (had) {
      NotifyPendingChanged();
      if (callbacks_.pending_gone) {
        callbacks_.pending_gone();
      }
    }
    NoteSystemCall();
  }

  void NotifyPendingChanged() {
    if (pending_changed_) {
      pending_changed_();
    }
  }

  /**
   * (Re)starts the push's call's countdown from now; it goes (failed) if its ring has not shown by then.
   * Called when the push arrives, on an answer and when the app comes up: each moves the deadline.
   */
  void RearmPending() {
    const double age = UptimeSec() - pending_since_;
    double wait = kPendingMaxSec - age;
    if (app_ready_) {
      wait = std::min(wait, pending_answered_ ? kPendingAnsweredSec : kPendingRingSec);
    } else if (!pending_answered_) {
      wait = std::min(wait, kPendingLockedRingSec - age);
    }
    wait = std::max(wait, 0.0);
    Note("timer_armed", wait);
    const uint64_t generation = ++pending_generation_;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(wait * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
                     if (generation != pending_generation_ || pending_ == nil) {
                       return;
                     }
                     Note("timer_fired");
                     NSLog(@"CallKit: the push's call found no ring");
                     [provider_ reportCallWithUUID:pending_ endedAtDate:nil reason:CXCallEndedReasonFailed];
                     ClearPending();
                   });
  }

  /** The provider the app reports to; replaced after a reset (OnReset). Main thread. */
  CXProvider* provider_ = nil;
  /** The provider's configuration and delegate, for a replacement (kept for the process). */
  CXProviderConfiguration* config_ = nil;
  id<CXProviderDelegate> delegate_ = nil;
  /** CallKit's delegate queue (serial; kept for the process). */
  dispatch_queue_t callkit_queue_ = nil;
  Callbacks callbacks_;
  /** callbacks_.audio_activation, for CallKit's queue. */
  std::mutex activation_mu_;
  std::function<void(bool active)> audio_activation_;
  /** The last activation told (OnAudioActivation), under activation_mu_. */
  bool audio_active_ = false;
  /** Calls on the CallKit screen, by call id (retained). */
  std::unordered_map<std::string, NSUUID*> calls_;
  /** Those of calls_ answered on the system screen (the call's own). */
  std::unordered_set<std::string> answered_;
  /** The caller's name each call on the screen was reported with (ReportIncoming). */
  std::unordered_map<std::string, std::string> names_;
  /** Answered on the screen, its media not connected yet: the line says "Connecting…" (ReportMediaConnected). */
  std::unordered_set<std::string> connecting_;
  /** CheckUnlockLater's current check; an older one does nothing. */
  uint64_t unlock_check_ = 0;
  /** Push calls reported to end at once whose completion has not run yet. */
  int ending_at_once_ = 0;
  /** The system call last told (NoteSystemCall). */
  SystemCall noted_system_call_ = SystemCall::None;
  /** The push's call, its ring not found yet (retained); nil: none. */
  NSUUID* pending_ = nil;
  bool pending_answered_ = false;
  /** UptimeSec() of the push. */
  double pending_since_ = 0;
  /** UptimeSec() of the last answer on this screen (the timing lines' `since_ms` for the call's steps); -1: none. */
  double answered_at_ = -1;
  /** Messaging is up: rings can be found (never reset; the vault stays unlocked). */
  bool app_ready_ = false;
  std::function<void()> pending_changed_;
  uint64_t pending_generation_ = 0;
};

IosCallSystemUi& Ui() {
  static IosCallSystemUi ui;
  return ui;
}

} // namespace
} // namespace pp::dude::platform

@interface PpCallKitDelegate : NSObject <CXProviderDelegate, PKPushRegistryDelegate>
@end

@implementation PpCallKitDelegate

// CallKit's queue (IosCallSystemUi's class comment): each hops to main without waiting; the action is fulfilled there.
- (void)providerDidReset:(CXProvider*)provider {
  dispatch_async(dispatch_get_main_queue(), ^{
    // A replaced provider's own reset (it was invalidated) is not the app's: the current one holds the calls.
    if (pp::dude::platform::Ui().IsCurrent(provider)) {
      pp::dude::platform::Ui().OnReset();
    }
  });
}

- (void)provider:(CXProvider*)provider performAnswerCallAction:(CXAnswerCallAction*)action {
  (void)provider;
  dispatch_async(dispatch_get_main_queue(), ^{
    pp::dude::platform::Ui().OnAnswer(action);
  });
}

- (void)provider:(CXProvider*)provider performEndCallAction:(CXEndCallAction*)action {
  (void)provider;
  dispatch_async(dispatch_get_main_queue(), ^{
    pp::dude::platform::Ui().OnEnd(action);
  });
}

- (void)provider:(CXProvider*)provider performSetMutedCallAction:(CXSetMutedCallAction*)action {
  (void)provider;
  dispatch_async(dispatch_get_main_queue(), ^{
    pp::dude::platform::Ui().OnSetMuted(action);
  });
}

- (void)provider:(CXProvider*)provider performSetHeldCallAction:(CXSetHeldCallAction*)action {
  (void)provider;
  [action fail];
}

- (void)provider:(CXProvider*)provider didActivateAudioSession:(AVAudioSession*)audioSession {
  (void)provider;
  (void)audioSession;
  NSLog(@"CallKit: audio session activated");
  pp::dude::platform::CallKitDiag("audio_session_activated");
  pp::dude::platform::Ui().OnAudioActivation(true); // here: the main thread may be waiting for it
  dispatch_async(dispatch_get_main_queue(), ^{
    pp::dude::platform::Ui().OnAudioSession(true);
  });
}

- (void)provider:(CXProvider*)provider didDeactivateAudioSession:(AVAudioSession*)audioSession {
  (void)provider;
  (void)audioSession;
  NSLog(@"CallKit: audio session deactivated");
  pp::dude::platform::CallKitDiag("audio_session_deactivated");
  pp::dude::platform::Ui().OnAudioActivation(false);
  dispatch_async(dispatch_get_main_queue(), ^{
    pp::dude::platform::Ui().OnAudioSession(false);
  });
}

- (void)pushRegistry:(PKPushRegistry*)registry
    didUpdatePushCredentials:(PKPushCredentials*)credentials
                     forType:(PKPushType)type {
  (void)registry;
  if (![type isEqualToString:PKPushTypeVoIP] || credentials.token.length == 0) {
    return;
  }
  const std::string token = pp::dude::platform::HexOf(credentials.token);
  {
    std::lock_guard lock(pp::dude::platform::g_voip_token_mu);
    pp::dude::platform::g_voip_token = token;
  }
  pp::dude::platform::IPushDeviceRegistrar::NotifyTokenChanged(token); // registers it with the relay
}

- (void)pushRegistry:(PKPushRegistry*)registry didInvalidatePushTokenForType:(PKPushType)type {
  (void)registry;
  if ([type isEqualToString:PKPushTypeVoIP]) {
    std::lock_guard lock(pp::dude::platform::g_voip_token_mu);
    pp::dude::platform::g_voip_token.clear();
  }
}

- (void)pushRegistry:(PKPushRegistry*)registry
    didReceiveIncomingPushWithPayload:(PKPushPayload*)payload
                              forType:(PKPushType)type
                withCompletionHandler:(void (^)(void))completion {
  (void)registry;
  if (![type isEqualToString:PKPushTypeVoIP]) {
    completion();
    return;
  }
  NSDictionary* dict = payload.dictionaryPayload;
  pp::dude::platform::Ui().OnCallPush(
      pp::dude::platform::JudgeCallPushAge(pp::dude::platform::SentAtOf(dict), pp::dude::platform::util::NowUnixMs()),
      completion);
}

@end

namespace pp::dude::platform {

void InstallIosCallSystemUi() {
  static bool installed = false;
  if (installed) {
    return;
  }
  installed = true;
  PpCallKitDelegate* delegate = [[PpCallKitDelegate alloc] init]; // kept for the process
  Ui().Start(delegate);
  ICallSystemUi::SetInstance(&Ui());
  PKPushRegistry* registry = [[PKPushRegistry alloc] initWithQueue:dispatch_get_main_queue()];
  registry.delegate = delegate;
  registry.desiredPushTypes = [NSSet setWithObject:PKPushTypeVoIP];
}

std::string IosCachedVoipToken() {
  std::lock_guard lock(g_voip_token_mu);
  return g_voip_token;
}

} // namespace pp::dude::platform
