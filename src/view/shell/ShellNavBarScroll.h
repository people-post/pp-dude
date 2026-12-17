#pragma once

#include "view/shell/NavBarCollapseModel.h"

#include <ui/base/ObserverPtr.h>
#include <ui/dom/EventListener.h>

#include <string>
#include "view/types/Names.h"

namespace ui {
class Element;
class ElementDocument;
class Event;
} // namespace ui

namespace pp::dude::view {

/**
 * The phone stack bar's scroll states (projects/nav-stacks NV001, nv5), read from the shown stack's top page: one
 * bubbling scroll listener on the shell document sets, on #shell-stack-bar,
 *
 * - `shell-stack-bar--scrolled`: content is under the bar, which shows its material and fade. A tab's first page: once
 *   its large title has scrolled away (ShellLargeTitleScroll, through SetFirstPageScrolled); a pushed page or a settings
 *   page: once its scroller marked `nav-bar-scroll` is off its top; a chat: always (the transcript runs under the bar).
 * - `shell-stack-bar--hidden`: the bar has slid up out of view (NavBarCollapseModel): a pushed page or settings page
 *   scrolled away from its top, a chat read away from its newest messages (never while searching it). First pages
 *   keep their bar.
 *
 * A chat that hides its bar also sets `chat-bar-hidden` on #shell-chat-overlay: its call bar and banners move up into
 * the bar's place. Classes change only when a state flips; RCSS transitions run the change (transform and opacity).
 */
class ShellNavBarScroll : public ui::EventListener {
public:
  /** What the shown stack's top entry is. */
  enum class Top { FirstPage, Chat, Page };

  ~ShellNavBarScroll() override { Detach(); }

  void Attach(ui::ElementDocument* document);
  void Detach();
  /** After a remount: finds the chat and the top page again and puts the bar's classes on the new elements. */
  void Refresh();
  /**
   * The shown stack's top entry changed (a push or pop, a tab picked, a remount). `page_host_id`: for a Page, the
   * element that holds the page and its scroller (the pushed layer, a settings page's view). The bar shows again,
   * except over a chat whose header was hidden.
   */
  void ShowTop(Top top, std::string page_host_id = {});
  /** A first page's large title has scrolled away (or come back). Kept across remounts. */
  void SetFirstPageScrolled(bool scrolled);

  void ProcessEvent(ui::Event& event) override;

private:
  void OnChatScroll(ui::Element* transcript);
  void OnPageScroll(ui::Element* scroller);
  /** The top page's scroller, if it has one marked `nav-bar-scroll`. */
  ui::Element* PageScroller() const;
  bool InPageHost(ui::Element* scroller) const;
  /** Puts the bar's classes (and the chat's) from the states. */
  void Apply();

  ui::ObserverPtr<ui::Element> document_;
  /** #shell-chat-overlay while a chat is open (phone). */
  ui::ObserverPtr<ui::Element> overlay_;
  Top top_ = Top::FirstPage;
  std::string page_host_id_;
  bool first_scrolled_ = false;
  bool page_scrolled_ = false;
  NavBarCollapseModel::Bar chat_;
  NavBarCollapseModel::Bar page_;
};

} // namespace pp::dude::view
