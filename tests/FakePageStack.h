#pragma once

#include "view/shell/ShellNavigationPorts.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace pp::dude::view {

/**
 * A tab's stack of pushed pages for controller tests: the page ports ShellHost fills (show_page, push_page,
 * has_transient, close_transient) and the popped notice it gives each page's owner, whichever way the page goes.
 * `wide`: a pick in a list replaces the column's pages (ShellHost::ShowPage beside the list); else it is pushed.
 */
struct FakePageStack {
  struct Page {
    std::string key;
    int id = 0;
  };
  std::vector<Page> pages;
  int next_id = 1;
  bool wide = false;
  /** ShellHost::SetOnTransientPopped: the owner hears every page go, top first. */
  std::function<void(const std::string& key, int page_id)> on_popped;

  void Bind(ShellNavigationPorts& nav) {
    nav.show_page = [this](const PaneSpec& spec) {
      if (wide) {
        while (Back()) {
        }
      }
      return Push(spec.key);
    };
    nav.push_page = [this](const PaneSpec& spec) { return Push(spec.key); };
    nav.push_transient = nav.push_page;
    nav.has_transient = [this](const int page_id) { return Find(page_id) != pages.end(); };
    nav.transient_on_shown_stack = nav.has_transient;
    nav.close_transient = [this](const int page_id) { Close(page_id); };
    nav.pop_transient = [this]() { Back(); };
  }

  int Push(const std::string& key) {
    pages.push_back({key, next_id});
    return next_id++;
  }

  /** The stack's back (its button, a swipe, the system back, Escape): the top page goes. */
  bool Back() {
    if (pages.empty()) {
      return false;
    }
    const Page top = pages.back();
    pages.pop_back();
    if (on_popped) {
      on_popped(top.key, top.id);
    }
    return true;
  }

  /** ShellHost::CloseTransient: page `page_id` and the pages over it go, top first, each with its notice. */
  void Close(const int page_id) {
    if (Find(page_id) == pages.end()) {
      return;
    }
    while (!pages.empty()) {
      const bool last = pages.back().id == page_id;
      Back();
      if (last) {
        break;
      }
    }
  }

  /** The top-most page of view `key` goes with the pages over it (a page taken away other than by its back). */
  bool CloseTopmost(const std::string& key) {
    for (auto it = pages.rbegin(); it != pages.rend(); ++it) {
      if (it->key == key) {
        Close(it->id);
        return true;
      }
    }
    return false;
  }

  std::string TopKey() const { return pages.empty() ? std::string() : pages.back().key; }
  size_t Count(const std::string& key) const {
    return static_cast<size_t>(
        std::count_if(pages.begin(), pages.end(), [&key](const Page& p) { return p.key == key; }));
  }
  std::vector<std::string> Keys() const {
    std::vector<std::string> keys;
    for (const Page& page : pages) {
      keys.push_back(page.key);
    }
    return keys;
  }

private:
  std::vector<Page>::iterator Find(const int page_id) {
    return std::find_if(pages.begin(), pages.end(), [page_id](const Page& p) { return p.id == page_id; });
  }
};

} // namespace pp::dude::view
