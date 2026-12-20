#pragma once

#include <functional>
#include <string>

namespace pp::dude::view {

/** What the shell's call chrome (the ring card, the call pages, the minimised chip) runs. Filled by the app. */
struct CallChromeActions {
  std::function<void()> accept_incoming;
  std::function<void()> accept_incoming_voice_only;
  std::function<void()> accept_incoming_with_charge;
  std::function<void()> decline_incoming;
  std::function<void()> leave_active;
  std::function<void()> retry_connect;
  /** A 1:1 failed page's "Call again". */
  std::function<void()> redial;
  std::function<void()> toggle_mute;
  std::function<void()> toggle_camera;
  std::function<void()> flip_camera;
  std::function<void()> toggle_speaker;
  /** The Audio menu's choice: an output's kind (CallOutputEntry::kind). */
  std::function<void(const std::string& kind)> choose_output;
  std::function<void()> open_mid_call_invite_picker;
  /** G022: "Make a group…"; the group banner's Join and Not now. */
  std::function<void()> make_group_from_call;
  std::function<void()> join_call_group_invite;
  std::function<void()> put_off_call_group_invite;
  /** V062: a guest's "Remove from call…" (asks, then removes) and "Add {name} to the group". */
  std::function<void(const std::string& identity)> remove_call_guest;
  std::function<void(const std::string& identity)> add_call_guest_to_group;
  std::function<void()> minimize_chrome;
  /** Desktop: the in-call card's blank area opens the call's chat. */
  std::function<void()> open_call_chat;
  /** V059: Immersive's spotlight — a roster row's stream_id; back to the grid; toggle fill / fit. */
  std::function<void(const std::string&)> spotlight_participant;
  std::function<void()> spotlight_grid;
  std::function<void()> spotlight_toggle_fill;
  /** Desktop: the first fill / fit choice while the frame's shape decides ("auto"): cover (true) or whole (false). */
  std::function<void(bool fill)> spotlight_choose_fill;
  std::function<void()> restore_chrome_from_minimized;
  /** #166: the minimised chip was dropped (side 1 left / 2 right, height 0..1000 in its band; CallChipDock). */
  std::function<void(int side, int y_permille, bool tucked)> set_minimized_place;
  std::function<void()> show_call_details;
};

} // namespace pp::dude::view
