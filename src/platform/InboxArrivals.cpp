#include "platform/InboxArrivals.h"

#include <algorithm>
#include "platform/types/Names.h"

namespace pp::dude::platform {

InboxArrivals& InboxArrivals::Instance() {
  static InboxArrivals instance;
  return instance;
}

InboxArrivals::ListenerId InboxArrivals::AddListener(std::function<void()> listener) {
  std::lock_guard lock(mu_);
  const ListenerId id = next_id_++;
  listeners_.emplace_back(id, std::move(listener));
  return id;
}

void InboxArrivals::RemoveListener(const ListenerId id) {
  if (id == 0) {
    return;
  }
  std::lock_guard lock(mu_);
  std::erase_if(listeners_, [id](const auto& listener) { return listener.first == id; });
}

bool InboxArrivals::Listed(const ListenerId id) const {
  std::lock_guard lock(mu_);
  return std::any_of(listeners_.begin(), listeners_.end(), [id](const auto& listener) { return listener.first == id; });
}

void InboxArrivals::NoteArrival() {
  std::vector<std::pair<ListenerId, std::function<void()>>> snapshot;
  {
    std::lock_guard lock(mu_);
    snapshot = listeners_;
  }
  for (const auto& [id, listener] : snapshot) {
    // Removed meanwhile (by an earlier listener of this dispatch, or another thread): not called.
    if (Listed(id) && listener) {
      listener();
    }
  }
}

} // namespace pp::dude::platform
