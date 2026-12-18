#pragma once

#include <ui/dom/EventListener.h>

#include <chrono>
#include <functional>
#include <optional>

namespace ui {
class Element;
class ElementDocument;
class Event;
} // namespace ui

namespace pp::dude::view {

/**
 * A round button's press is seen before its action takes it away (components.rcss, Press; docs/ui/INPUT.md). Most
 * round buttons do: a back or close takes its page away, the AI menu opens the drawer over itself. A quick tap lifts the
 * finger before the swell is done (Motion::kPress) and the click starts the motion at once, so the button left or was
 * covered while it had hardly grown. A button outside the round family that swells the same way and opens something
 * over or beside itself (the composer's plus and its card) asks for the same with kHoldClass.
 *
 * This listener on the shell document marks the pressed button (`.shell-circle-btn`, or kHoldClass) with
 * kPressedClass, which the stylesheet swells like :active, and keeps the mark until the swell is done and the finger is
 * up. The button's click waits for the same moment: it is stopped in the capture phase and played then
 * (Element::Click, so the button's own handler runs). A press held past the swell clicks at once, as before; the
 * keyboard's or a program's click (no press behind it) too. A button destroyed meanwhile clicks nothing.
 */
class RoundButtonPress : public ui::EventListener {
public:
  using Clock = std::chrono::steady_clock;
  /** A button that is no round button (`.shell-circle-btn`) but keeps its press the same way. */
  static constexpr const char* kHoldClass = "press-hold";
  /** The pressed button, while the swell lasts: the stylesheet swells it as :active. */
  static constexpr const char* kPressedClass = "press-held";

  explicit RoundButtonPress(std::function<Clock::time_point()> now);
  ~RoundButtonPress() override;

  /** Listens on `document` (once; a new document moves the listeners). */
  void Attach(ui::ElementDocument* document);
  void Detach();

  /** The frame tick: once the swell is done, drops the mark (the finger up) and plays the click that waited. */
  void Tick();
  /** Seconds until Tick has something to do, for the shell's wake-up; none while nothing waits on the clock. */
  std::optional<double> SecondsUntilDue() const;

  void ProcessEvent(ui::Event& event) override;
  void OnDetach(ui::Element* element) override;

private:
  /** Drops the mark and the ride on the button (which then hears nothing more from it). */
  void Forget();
  /** Plays the click that waits for the swell, now. */
  void PlayWaitingClick();
  bool SwellDone() const;

  std::function<Clock::time_point()> now_;
  ui::ElementDocument* document_ = nullptr;
  /** The pressed round button while it is alive (this listener rides on it to hear it destroyed). */
  ui::Element* button_ = nullptr;
  Clock::time_point pressed_at_{};
  bool finger_down_ = false;
  bool click_waits_ = false;
  bool clicking_ = false;
  bool removing_ = false;
};

} // namespace pp::dude::view
