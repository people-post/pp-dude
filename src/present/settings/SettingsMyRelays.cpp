#include "present/settings/SettingsMyRelays.h"
#include "view/ViewSystem.h"

#include "present/settings/MyRelays.h"
#include "present/settings/NodeClaim.h"
#include "present/settings/NodeRelays.h"
#include "common/runtime/AppRuntime.h"
#include "present/types/Names.h"
#include "view/Clipboard.h"
#include "view/UserFeedback.h"

#include <utility>

namespace pp::dude::present {

SettingsMyRelays::SettingsMyRelays(const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                                   std::function<void(const Error&)> report_failure)
    : commands_(commands),
      feedback_(feedback),
      report_failure_(std::move(report_failure)),
      model_(MyRelaysActions{
          .start_add = [this]() { StartAdd(); },
          .cancel_add = [this]() { CancelAdd(); },
          .add = [this]() { Add(); },
          .scan_link = [this]() { ScanLink(); },
          .make_preferred = [this](const int index) { MakePreferred(index); },
          .remove = [this](const int index) { Remove(index); },
          .copy_link = [this](const int index) { CopyLink(index); },
      }) {}

SettingsMyRelays::~SettingsMyRelays() {
  *alive_ = false;
  if (watching_ && commands_.watch_my_relays) {
    commands_.watch_my_relays(nullptr);
  }
}

void SettingsMyRelays::Watch() {
  if (!commands_.watch_my_relays) {
    return; // set again at every read: the ports may have been bound anew (a profile reset)
  }
  watching_ = true;
  std::weak_ptr<bool> alive = alive_;
  commands_.watch_my_relays([this, alive]() {
    AppRuntime::PostUI([this, alive]() {
      if (auto live = alive.lock(); live && *live) {
        Refresh();
      }
    });
  });
}

void SettingsMyRelays::Refresh() {
  if (!commands_.my_relays) {
    Show(Error("Messaging is not ready"), Error("Messaging is not ready"));
    return;
  }
  Watch();
  const uint64_t count = ++refresh_count_;
  std::weak_ptr<bool> alive = alive_;
  // The ports copied here, on the UI thread: the commands are bound anew (a quit, a profile reset) on this thread only.
  // Both lists in one task: the page shows them, and what Add relay… offers, from the same read.
  AppRuntime::PostWorkerNormal([this, count, alive, list = commands_.my_relays, nodes = commands_.node_relays]() {
    auto listed = list();
    auto listed_nodes = nodes ? nodes() : Roe<NodeRelaysView>(Error("Messaging is not ready"));
    AppRuntime::PostUI(
        [this, count, alive, listed = std::move(listed), listed_nodes = std::move(listed_nodes)]() mutable {
          if (auto live = alive.lock(); live && *live && count == refresh_count_) {
            Show(std::move(listed), std::move(listed_nodes));
          }
        });
  });
}

void SettingsMyRelays::Show(Roe<MyRelaysView> listed, Roe<NodeRelaysView> nodes) {
  nodes_.Show(std::move(nodes));
  // Messaging not up (or no account yet): nothing to show, and nothing to report.
  view_ = listed ? std::move(*listed) : MyRelaysView{};
  model_.state().rows.clear();
  model_.state().rows.reserve(view_.relays.size());
  for (const MyRelayRowView& relay : view_.relays) {
    model_.state().rows.push_back({.origin = relay.origin.c_str(),
                                   .label = relay.label.c_str(),
                                   .state = relay.state.c_str(),
                                   .state_kind = relay.state_kind.c_str(),
                                   .reach = relay.reach.c_str(),
                                   .reach_failed = relay.reach_failed,
                                   .preferred = relay.preferred,
                                   .can_make_preferred = relay.can_make_preferred,
                                   .can_remove = relay.can_remove,
                                   .has_link = !relay.link.empty()});
  }
  // The whole line, its host in its place (the RML cannot put one into a string).
  model_.state().org_identity_mismatch =
      view_.org_identity_mismatch.empty()
          ? ""
          : ViewText("settings.relays.org_identity_mismatch", {{"host", MyRelayLabel(view_.org_identity_mismatch)}})
                .c_str();
  model_.state().shown = !model_.state().rows.empty();
  model_.state().editable = view_.editable;
  // One field takes both kinds of link (ON003): it shows while either list has room.
  model_.state().can_add = view_.can_add || nodes_.CanAdd();
  if (!model_.state().can_add) {
    model_.state().adding = false;
  } else if (!pending_draft_.empty() && !model_.state().busy) {
    StartAdd();
    model_.state().draft = pending_draft_.c_str();
  }
  pending_draft_.clear();
  model_.Changed();
}

void SettingsMyRelays::StartAdd() {
  model_.state().adding = model_.state().can_add;
  model_.state().can_scan = static_cast<bool>(commands_.scan_relay_link);
  model_.state().draft = "";
  model_.state().add_error = "";
  model_.Changed();
}

void SettingsMyRelays::StartAddWith(const std::string& text) {
  pending_draft_ = text;
  Refresh(); // the field opens with it once the lists say there is room
}

void SettingsMyRelays::CancelAdd() {
  model_.state().adding = false;
  model_.state().add_error = "";
  model_.Changed();
}

void SettingsMyRelays::Add() {
  if (model_.state().busy || !model_.state().adding) {
    return;
  }
  AddNow(model_.state().draft.c_str());
}

void SettingsMyRelays::ScanLink() {
  if (model_.state().busy || !model_.state().adding || !commands_.scan_relay_link) {
    return;
  }
  std::weak_ptr<bool> alive = alive_;
  commands_.scan_relay_link([this, alive](std::string text) {
    if (auto live = alive.lock(); !live || !*live || model_.state().busy || !model_.state().adding) {
      return;
    }
    // The QR code's text is checked as a pasted link is (it never runs anything): shown, then added.
    model_.state().draft = text.c_str();
    AddNow(text);
  });
}

void SettingsMyRelays::AddNow(const std::string& typed) {
  // What the field holds picks the add (own-node-screens ON003, ON007): a new node's claim code is claimed, a node's
  // `pp-relay-v1:` link added as a node relay, anything else as an https relay's link.
  const RelayAddKind kind = RelayAddKindOf(typed);
  const std::function<Roe<void>(const std::string&)>& add = kind == RelayAddKind::kNodeClaim  ? commands_.claim_node
                                                            : kind == RelayAddKind::kNodeLink ? commands_.add_node_relay
                                                                                              : commands_.add_my_relay;
  if (!add) {
    report_failure_(Error("Messaging is not ready"));
    return;
  }
  model_.state().busy = true;
  model_.state().claiming = kind == RelayAddKind::kNodeClaim;
  model_.state().add_error = "";
  model_.Changed();
  std::weak_ptr<bool> alive = alive_;
  AppRuntime::PostWorkerNormal([this, typed, alive, add, kind]() {
    Roe<void> added = add(typed);
    AppRuntime::PostUI([this, alive, added = std::move(added), kind]() {
      if (auto live = alive.lock(); !live || !*live) {
        return;
      }
      model_.state().busy = false;
      model_.state().claiming = false;
      if (!added) {
        // Under the field: the user fixes it there.
        model_.state().add_error = (kind == RelayAddKind::kNodeClaim  ? NodeClaimFailureText(added.error())
                                    : kind == RelayAddKind::kNodeLink ? NodeRelayFailureText(added.error())
                                                                      : MyRelaysFailureText(added.error()))
                                       .c_str();
        model_.Changed();
        return;
      }
      model_.state().adding = false;
      model_.state().add_error = "";
      model_.state().draft = "";
      Refresh();
      UserFeedback::Ok(ViewText(kind == RelayAddKind::kNodeClaim  ? "settings.node_relays.claimed"
                                : kind == RelayAddKind::kNodeLink ? "settings.node_relays.added"
                                                                  : "settings.relays.added"));
    });
  });
}

const MyRelayRowView* SettingsMyRelays::RowAt(const int index) const {
  if (index < 0 || index >= static_cast<int>(view_.relays.size())) {
    return nullptr;
  }
  return &view_.relays[static_cast<size_t>(index)];
}

void SettingsMyRelays::MakePreferred(const int index) {
  const MyRelayRowView* row = RowAt(index);
  if (!row || !row->can_make_preferred) {
    return;
  }
  Change(row->origin, commands_.make_relay_preferred, ViewText("settings.relays.made_preferred"));
}

void SettingsMyRelays::Remove(const int index) {
  const MyRelayRowView* row = RowAt(index);
  if (!row || !row->can_remove || !feedback_.show_confirm) {
    return;
  }
  const auto& show_confirm =
      feedback_.show_confirm_destructive ? feedback_.show_confirm_destructive : feedback_.show_confirm;
  show_confirm(
      ViewText("settings.relays.remove_confirm_title"),
      ViewText("settings.relays.remove_confirm_message", {{"relay", row->label}}),
      // The origin, not the row: the list may be read again (and reordered) while the dialog is open.
      [this, origin = row->origin](const bool ok) {
        if (ok) {
          Change(origin, commands_.remove_my_relay, ViewText("settings.relays.removed"));
        }
      },
      ViewText("settings.relays.remove_confirm_ok"));
}

void SettingsMyRelays::CopyLink(const int index) {
  const MyRelayRowView* row = RowAt(index);
  if (!row || row->link.empty()) {
    return;
  }
  // What another person (or another app of ours) adds this relay by: its address with its ID (MR008).
  if (CopyToClipboard(row->link)) {
    UserFeedback::Ok(ViewText("settings.relays.link_copied"));
  }
}

void SettingsMyRelays::Change(const std::string& origin, std::function<Roe<void>(const std::string& origin)> change,
                              const std::string& done) {
  if (origin.empty() || model_.state().busy) {
    return;
  }
  if (!change) {
    report_failure_(Error("Messaging is not ready"));
    return;
  }
  model_.state().busy = true;
  model_.Changed();
  std::weak_ptr<bool> alive = alive_;
  AppRuntime::PostWorkerNormal([this, alive, origin, change = std::move(change), done]() {
    Roe<void> changed = change(origin);
    AppRuntime::PostUI([this, alive, changed = std::move(changed), done]() {
      if (auto live = alive.lock(); !live || !*live) {
        return;
      }
      model_.state().busy = false;
      Refresh();
      if (!changed) {
        report_failure_(Error(MyRelaysFailureText(changed.error())));
        return;
      }
      UserFeedback::Ok(done);
    });
  });
}

} // namespace pp::dude::present
