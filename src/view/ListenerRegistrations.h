#pragma once

#include <ui/base/ID.h>
#include <ui/base/ObserverPtr.h>
#include <ui/dom/Element.h>
#include <ui/dom/EventListener.h>

#include <algorithm>
#include <utility>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * The listeners one EventListener has put on elements, each held by ObserverPtr. Remove and Clear take off only those
 * whose element is still there; the destructor clears. So the owner and its elements may go in either order: the window
 * before the host (the app) or the host before the window (tests), and a remount may free an element the owner still
 * names. Remove matches by address and never reads through the pointer it is given.
 *
 * Declare it as the owner's last member: it is destroyed first, while the rest of the owner is still whole (the UI
 * calls the owner's OnDetach for each listener taken off). UI thread.
 */
class ListenerRegistrations {
public:
  explicit ListenerRegistrations(ui::EventListener& owner) : owner_(owner) {}
  ~ListenerRegistrations() { Clear(); }
  ListenerRegistrations(const ListenerRegistrations&) = delete;
  ListenerRegistrations& operator=(const ListenerRegistrations&) = delete;

  void Add(ui::Element* element, const ui::EventId id, const bool in_capture_phase = false) {
    if (element == nullptr) {
      return;
    }
    // Forget the ones whose element went (the UI already dropped their listeners): an address may come back.
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [](const Entry& entry) { return !entry.element; }),
                   entries_.end());
    element->AddEventListener(id, &owner_, in_capture_phase);
    entries_.push_back({element, element->GetObserverPtr(), id, in_capture_phase});
  }

  void Remove(const ui::Element* element, const ui::EventId id, const bool in_capture_phase = false) {
    const auto it = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) {
      return entry.address == element && entry.id == id && entry.in_capture_phase == in_capture_phase;
    });
    if (it == entries_.end()) {
      return;
    }
    Entry entry = std::move(*it);
    entries_.erase(it);
    TakeOff(entry);
  }

  void Clear() {
    std::vector<Entry> entries = std::move(entries_);
    entries_.clear();
    for (Entry& entry : entries) {
      TakeOff(entry);
    }
  }

private:
  struct Entry {
    const ui::Element* address = nullptr; // for matching only: never read through
    ui::ObserverPtr<ui::Element> element;
    ui::EventId id{};
    bool in_capture_phase = false;
  };

  void TakeOff(Entry& entry) {
    if (ui::Element* element = entry.element.get()) {
      element->RemoveEventListener(entry.id, &owner_, entry.in_capture_phase);
    }
  }

  ui::EventListener& owner_;
  std::vector<Entry> entries_;
};

} // namespace pp::dude::view
