#pragma once

#include <ui/dom/EventListener.h>

#include <functional>

namespace ui {
class ElementDocument;
class Event;
} // namespace ui

namespace pp::dude::view {

/** A pointer event's position, in the window's pixels. */
struct PointerPx {
  float x = 0.f;
  float y = 0.f;
};
PointerPx PointerOf(ui::Event& event);

/** What following the pointer after the microphone's press reports. UI thread. */
struct VoicePressFollowPorts {
  /** The pointer moved (pixels). */
  std::function<void(float x_px, float y_px)> moved;
  /** The pointer was released. */
  std::function<void()> released;
};

/**
 * Follows the pointer over the whole document of a press on the composer's microphone, so a finger that slid off the
 * button still ends the recording. Arm (the press) remembers the document; Follow listens on it until Unfollow.
 */
class VoicePressFollow : public ui::EventListener {
public:
  explicit VoicePressFollow(VoicePressFollowPorts ports) : ports_(std::move(ports)) {}
  ~VoicePressFollow() override;
  VoicePressFollow(const VoicePressFollow&) = delete;
  VoicePressFollow& operator=(const VoicePressFollow&) = delete;

  /** The press: its document is the one Follow listens on (none when its target has no document). */
  void Arm(ui::Event& press);
  /** Listens for the pointer's moves and release on the armed document (nothing when none is armed). */
  void Follow();
  /** Stops listening. */
  void Unfollow();

  void ProcessEvent(ui::Event& event) override;

private:
  VoicePressFollowPorts ports_;
  ui::ElementDocument* armed_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
};

} // namespace pp::dude::view
