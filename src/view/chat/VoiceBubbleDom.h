#pragma once

#include <ui/dom/EventListener.h>

#include <functional>
#include <optional>
#include <string>

namespace ui {
class Element;
class ElementDocument;
class Event;
} // namespace ui

namespace pp::dude::view {

/** A page element by id (null when it is not on screen). */
using ElementLookup = std::function<ui::Element*(const std::string& element_id)>;

/** What a voice bubble or a sound file's card shows in place, without a redraw of the transcript. */
struct VoiceBubbleShown {
  /** The played layer's width and the knob's place, in percent of the bar. */
  int fill_percent = 0;
  /** The time line; nullopt leaves it as it is. */
  std::optional<std::string> time;
  /** The play / pause icon; nullopt leaves it as it is. */
  std::optional<bool> playing;
};

/** Sets the parts of the bubble keyed `key` (VoiceElementKey): `vf-` fill, `vn-` knob, `vt-` time, `vp-` button. */
void ShowVoiceBubble(const ElementLookup& element, const std::string& key, const VoiceBubbleShown& shown);

/** Where along a bar (left edge `left`, `width`, same unit as `x`) a pointer at `x` is, 0..1; 0 for an empty bar. */
double SeekFractionAt(float x, float left, float width);

/** What a drag on a sound file's bar reports. All called on the UI thread. */
struct VoiceSeekDragPorts {
  ElementLookup element;
  /** The pointer moved over the bar to `fraction` (0..1). */
  std::function<void(double fraction)> moved;
  /** The pointer was released; nullopt when the bar is gone by then. */
  std::function<void(std::optional<double> fraction)> released;
  /** The page went away during the drag: it is over, nothing to undo on screen. */
  std::function<void()> lost;
};

/**
 * Follows the pointer from a press on a sound file's bar (`vk-` + key) until it is released, over the whole document
 * (the pointer may leave the bar). UI thread.
 */
class VoiceSeekDrag : public ui::EventListener {
public:
  explicit VoiceSeekDrag(VoiceSeekDragPorts ports) : ports_(std::move(ports)) {}
  ~VoiceSeekDrag() override;
  VoiceSeekDrag(const VoiceSeekDrag&) = delete;
  VoiceSeekDrag& operator=(const VoiceSeekDrag&) = delete;

  /**
   * Starts following from `press` on the bar of `key`: the fraction under the pointer, or nullopt (the bar or its
   * document is not there; nothing is followed). A drag still going is dropped first, without a report.
   */
  std::optional<double> Begin(ui::Event& press, const std::string& key);
  /** Stops following, without a report. */
  void Cancel();
  bool Active() const { return !key_.empty(); }

  void ProcessEvent(ui::Event& event) override;
  void OnDetach(ui::Element* element) override;

private:
  /** The fraction of the bar under the pointer of `ev`; nullopt when the bar is gone. */
  std::optional<double> PointerFraction(ui::Event& ev) const;

  VoiceSeekDragPorts ports_;
  ui::ElementDocument* doc_ = nullptr; // the document whose pointer is followed
  std::string key_;                    // the bar's key while a drag goes on
  bool removing_ = false;              // set while this class removes its own listeners (OnDetach comes for those too)
};

} // namespace pp::dude::view
