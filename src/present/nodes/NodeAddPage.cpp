#include "present/nodes/NodeAddPage.h"

#include "present/settings/NodeClaim.h"
#include "i18n/LocalizationService.h"
#include "core/net/RelayLink.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** What an add answers: the key of the node added, or why not. */
using Added = Roe<std::string>;

/** The relay key a `pp-relay-v1:` link in `text` names; empty when it names none. */
std::string KeyOfLink(const std::string& text) {
  auto link = FindRelayLink(text);
  return link ? link->relay_id.ToString() : std::string();
}

} // namespace

NodeAddPage::NodeAddPage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view,
                         Hooks hooks)
    : commands_(commands), app_(app), view_(view), hooks_(std::move(hooks)) {}

bool NodeAddPage::Shown() const {
  return page_id_ != 0 && (!app_.page_open || app_.page_open(page_id_));
}

void NodeAddPage::Show() {
  if (view_.add) {
    view_.add(shown_);
  }
}

void NodeAddPage::Open(const std::string& text) {
  if (work_.Busy()) {
    return; // an add under way keeps its page
  }
  work_.Forget();
  added_key_.clear();
  shown_ = view::NodeAddShown{.draft = text.c_str(), .can_scan = static_cast<bool>(app_.scan)};
  Show();
  if (!Shown()) {
    page_id_ = app_.push_page ? app_.push_page(view::kNodeAddKey) : 0;
  }
}

void NodeAddPage::Submit(const std::string& text) {
  if (work_.Busy() || shown_.stage == view::NodeAddStage::Done) {
    return;
  }
  shown_.draft = text.c_str();
  const RelayAddKind kind = RelayAddKindOf(text);
  if (kind == RelayAddKind::kHttps) {
    shown_.error = Tr("nodes.add.not_a_node").c_str();
    Show();
    return;
  }
  const bool claim = kind == RelayAddKind::kNodeClaim;
  std::function<Added()> call;
  if (claim && commands_.claim) {
    call = [claim_node = commands_.claim, text]() -> Added {
      auto link = claim_node(text);
      if (!link) {
        return link.error();
      }
      return KeyOfLink(*link);
    };
  } else if (!claim && commands_.add_link) {
    call = [add = commands_.add_link, text]() -> Added {
      if (auto added = add(text); !added) {
        return added.error();
      }
      return KeyOfLink(text);
    };
  }
  if (!call) {
    shown_.error = Tr("settings.node_relays.error.not_ready").c_str();
    Show();
    return;
  }
  shown_.stage = claim ? view::NodeAddStage::Claiming : view::NodeAddStage::Checking;
  shown_.error = "";
  Show();
  work_.Run<Added>(std::move(call), [this, claim](Added added) {
    if (!added) {
      shown_.stage = view::NodeAddStage::Enter;
      shown_.error = (claim ? NodeClaimFailureText(added.error()) : NodeRelayFailureText(added.error())).c_str();
      Show();
      return;
    }
    added_key_ = *added;
    shown_.stage = view::NodeAddStage::Done;
    if (app_.ok) {
      app_.ok(Tr(claim ? "settings.node_relays.claimed" : "settings.node_relays.added"));
    }
    Show();
    if (hooks_.added) {
      hooks_.added(added_key_); // the list is read again, and Listed fills Done's row
    }
  });
}

void NodeAddPage::Scan() {
  if (work_.Busy() || !app_.scan || shown_.stage == view::NodeAddStage::Done) {
    return;
  }
  app_.scan([this](std::string text) {
    if (text.empty() || !Shown()) {
      return;
    }
    Submit(text);
  });
}

void NodeAddPage::Listed(const std::string& key, const view::NodeRow& row, const bool ours) {
  if (key.empty() || key != added_key_) {
    return;
  }
  shown_.added = row;
  shown_.can_price = ours && static_cast<bool>(commands_.set_offer);
  shown_.can_invite = ours && static_cast<bool>(commands_.invite);
  Show();
}

void NodeAddPage::Price() {
  if (shown_.can_price && hooks_.price) {
    hooks_.price(added_key_);
  }
}

void NodeAddPage::Invite() {
  if (shown_.can_invite && hooks_.invite) {
    hooks_.invite(added_key_);
  }
}

} // namespace pp::dude::present
