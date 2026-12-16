#pragma once

#include "present/CallPresenter.h"
#include "present/CallController.h"

#include <optional>

namespace pp::dude::present {

/**
 * Test seam into CallController (a friend): the presenter's screen and kept failed page it draws from, and the render
 * steps. The in-call / outgoing paths enter through `in_call_.active` + SyncShellState: the real RenderInCall needs a
 * live media backend, so those tests do not exercise it.
 */
struct CallControllerTestAccess {
  static CallScreen& Screen(CallController& c) { return c.presenter_.ScreenForTest(); }
  static std::optional<CallFailedPage>& Failed(CallController& c) { return c.presenter_.FailedPageForTest(); }
  static void Render(CallController& c) { c.Render(); }
  static void RenderAwaitingRing(CallController& c) { c.RenderAwaitingRing(); }
  /** What RenderInCall ends with, without a live media backend behind it. */
  static void InCallSync(CallController& c) {
    c.in_call_.active = true;
    c.SyncShellState();
  }
  static CallInProgressState& InCall(CallController& c) { return c.in_call_; }
  static void ApplySpotlight(CallController& c) { c.ApplySpotlightToState(c.in_call_); }
  static void NoteActiveSpeaker(CallController& c, const MediaEngineHealth& engine, const float self_level,
                                const int64_t now_ms) {
    c.NoteActiveSpeaker(engine, self_level, now_ms);
  }
  static CallRingState& Ring(CallController& c) { return c.ring_; }
  static CallMetricsTracker& Metrics(CallController& c) { return c.metrics_; }
  /** One frame of the desktop's call with its picture off screen (SubmitVideoTiles' branch). */
  static void TilesOffScreen(CallController& c, const int64_t now_ms) { c.NoteTilesOffScreen(now_ms); }
  static void OpenChatOfAnswered(CallController& c, const std::string& answered, const std::string& thread_id) {
    c.OpenChatOfAnswered(answered, thread_id);
  }
  static void EndCall(CallController& c) {
    c.in_call_ = {};
    c.ring_ = {};
    c.SyncShellState();
  }
};

} // namespace pp::dude::present
