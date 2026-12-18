#pragma once

#include <ui/dom/EventListener.h>

#include <functional>
#include <optional>
#include <string>

#include "view/ShellTypes.h"

namespace ui {
class Element;
class ElementDocument;
class Event;
} // namespace ui

namespace pp::dude::view {

/**
 * What holds the keyboard (docs/ui/INPUT.md, The keyboard). The keyboard is the on-screen keyboard or the emoji
 * keyboard, one at a time. It belongs to the field it types into, and the field to what was in front of the window
 * when the field took it (FrontOf: a page of a tab's stack, a layer, the drawer, a dialog...). It stays up only while
 * that is still in front: whatever takes it away (a back by button, swipe or key, a tab, a page pushed over it, a layer
 * or the drawer opened over it) takes the keyboard with it.
 *
 * This listener on the shell document records the owner when a text field takes the focus (where fields bring up an
 * on-screen keyboard: `applies`); the emoji keyboard records it when it comes up (Take). The shell asks OwnerLeft
 * whenever it lays out what is in front again, and lets the keyboard go when it says so.
 */
class ShellKeyboard : public ui::EventListener {
public:
  /**
   * What is in front of the window, as a key that changes whenever what is in front does: the PIN gate, the ring, a
   * call page over everything, a dialog, the top layer, or the shown tab and the top of its stack (its chat, the page,
   * the section; the drawer over it; the wide layout's main pane). Equal keys: the same thing is still in front.
   */
  static std::string FrontOf(const ShellState& state);

  /** `front`: what is in front now (FrontOf). `applies`: whether a focused field brings up an on-screen keyboard. */
  ShellKeyboard(std::function<std::string()> front, std::function<bool()> applies);
  ~ShellKeyboard() override;

  /** Listens on `document` (once; a new document moves the listener). */
  void Attach(ui::ElementDocument* document);
  void Detach();

  /** A keyboard came up for what is in front now (the emoji keyboard). */
  void Take();
  /** True when the keyboard's owner is no longer in front: the owner is forgotten, the caller lets the keyboard go. */
  bool OwnerLeft();
  /** The keyboard went: nothing holds it. */
  void Forget() { owner_.reset(); }
  const std::optional<std::string>& Owner() const { return owner_; }

  void ProcessEvent(ui::Event& event) override;
  /** The document went (destroyed before this listener): nothing to detach from any more. */
  void OnDetach(ui::Element* element) override;

  /** A field that types text (and so brings up the on-screen keyboard): a text input of any kind, or a textarea. */
  static bool TypesText(const ui::Element* element);

private:
  std::function<std::string()> front_;
  std::function<bool()> applies_;
  ui::ElementDocument* document_ = nullptr;
  std::optional<std::string> owner_;
};

} // namespace pp::dude::view
