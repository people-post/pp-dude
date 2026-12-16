#include "view/CallConflictCopy.h"

#include "view/ViewSystem.h"
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

/** What answering ends, in the words of the call it ends (V064). */
std::string EndingHint(const CallConflictNames& names, const std::string& caller) {
  if (names.same_peer) {
    return ViewText("call.ring.conflict_hint_same_peer", {{"caller", caller}});
  }
  if (names.ending_group) {
    return names.ending.empty() ? ViewText("call.ring.conflict_hint_group_unnamed")
                                : ViewText("call.ring.conflict_hint_group", {{"group", names.ending}});
  }
  return names.ending.empty() ? ViewText("call.ring.conflict_hint_unnamed")
                              : ViewText("call.ring.conflict_hint", {{"peer", names.ending}});
}

} // namespace

CallConflictCopy MakeCallConflictCopy(const bool has_conflict, const CallConflictNames& names) {
  if (!has_conflict) {
    return {
        .eyebrow = ViewText("call.ring.eyebrow"),
        .title = {},
        .accept_label = ViewText("call.ring.accept"),
        .decline_label = ViewText("call.ring.decline"),
        .hint = {},
    };
  }

  const std::string caller = names.caller.empty() ? ViewText("call.label.someone") : names.caller;
  CallConflictCopy copy;
  copy.eyebrow = ViewText("call.ring.already_calling");
  copy.title = ViewText("call.ring.conflict_title", {{"caller", caller}});
  copy.accept_label = ViewText("call.ring.end_and_accept");
  copy.decline_label = ViewText("call.ring.ignore");
  copy.hint = EndingHint(names, caller);
  return copy;
}

CallerName MakeCallerName(const std::string& known_name) {
  if (known_name.empty()) {
    return {.label = ViewText("call.label.stranger"), .unknown = true};
  }
  return {.label = known_name, .unknown = false};
}

std::string PeerLabel(const std::string& identity, const std::string& known_name) {
  return identity.empty() ? std::string() : MakeCallerName(known_name).label;
}

} // namespace pp::dude::view
