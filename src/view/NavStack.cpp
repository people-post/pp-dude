// NavStack: declared in view/ShellTypes.h beside the entries it holds.
#include "view/ShellTypes.h"

#include <algorithm>
#include <utility>

namespace pp::dude::view {

namespace {

bool IsPage(const NavEntry& entry) {
  return entry.kind == NavEntryKind::Page;
}

} // namespace

bool NavStack::HasChat() const {
  return !entries_.empty() && entries_.front().kind == NavEntryKind::Chat;
}

std::size_t NavStack::PageCount() const {
  return static_cast<std::size_t>(std::count_if(entries_.begin(), entries_.end(), IsPage));
}

const PaneState* NavStack::TopPage() const {
  const auto it = std::find_if(entries_.rbegin(), entries_.rend(), IsPage);
  return it == entries_.rend() ? nullptr : &it->page;
}

const PaneState* NavStack::PageUnderTopPage() const {
  auto it = std::find_if(entries_.rbegin(), entries_.rend(), IsPage);
  if (it == entries_.rend()) {
    return nullptr;
  }
  it = std::find_if(std::next(it), entries_.rend(), IsPage);
  return it == entries_.rend() ? nullptr : &it->page;
}

bool NavStack::HasPage(const int id) const {
  return std::any_of(entries_.begin(), entries_.end(),
                     [id](const NavEntry& entry) { return IsPage(entry) && entry.page.id == id; });
}

std::string NavStack::ChatThread() const {
  return HasChat() ? entries_.front().thread_id : std::string();
}

bool NavStack::OpenChat(std::string thread_id) {
  if (HasChat()) {
    entries_.front().thread_id = std::move(thread_id);
    return false;
  }
  entries_.insert(entries_.begin(), NavEntry{.kind = NavEntryKind::Chat, .thread_id = std::move(thread_id)});
  return true;
}

bool NavStack::CloseChat() {
  if (!HasChat()) {
    return false;
  }
  entries_.erase(entries_.begin());
  return true;
}

void NavStack::PushPage(PaneState page) {
  entries_.push_back(NavEntry{.kind = NavEntryKind::Page, .page = std::move(page)});
}

std::vector<NavEntry> NavStack::Split(const std::size_t from) {
  if (from >= entries_.size()) {
    return {};
  }
  std::vector<NavEntry> taken(std::make_move_iterator(entries_.begin() + static_cast<std::ptrdiff_t>(from)),
                              std::make_move_iterator(entries_.end()));
  entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(from), entries_.end());
  return taken;
}

void NavStack::Append(std::vector<NavEntry> entries) {
  for (NavEntry& entry : entries) {
    entries_.push_back(std::move(entry));
  }
}

std::optional<PaneState> NavStack::PopPage() {
  const auto top = std::find_if(entries_.rbegin(), entries_.rend(), IsPage);
  if (top == entries_.rend()) {
    return std::nullopt;
  }
  PaneState page = std::move(top->page);
  entries_.erase(std::prev(top.base()), entries_.end());
  return page;
}

} // namespace pp::dude::view
