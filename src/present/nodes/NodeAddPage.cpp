#include "present/nodes/NodeAddPage.h"

#include "present/settings/NodeClaim.h"
#include "i18n/LocalizationService.h"
#include "core/net/RelayLink.h"

#include <optional>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

// The node relay add's codes: a relay already in the list; one whose certificate names this account, added without the
// person's word (pp-cpp-comms NodeRelaysWorkflow).
constexpr char kAlreadyListed[] = "relay_already_listed";
constexpr char kOwnerWordNeeded[] = "relay_owner_word_needed";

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
  asked_text_.clear();
  asked_claim_ = false;
  shown_ = view::NodeAddShown{.draft = text.c_str(), .can_scan = static_cast<bool>(app_.scan)};
  Show();
  if (!Shown()) {
    page_id_ = app_.push_page ? app_.push_page(view::kNodeAddKey) : 0;
  }
}

void NodeAddPage::Submit(const std::string& text) {
  if (work_.Busy() || shown_.stage != view::NodeAddStage::Enter) {
    return;
  }
  shown_.draft = text.c_str();
  const RelayAddKind kind = RelayAddKindOf(text);
  if (kind == RelayAddKind::kHttps) {
    shown_.error = Tr("nodes.add.not_a_node").c_str();
    Show();
    return;
  }
  if (kind == RelayAddKind::kNodeClaim) {
    if (!commands_.claim) {
      shown_.error = Tr("settings.node_relays.error.not_ready").c_str();
      Show();
      return;
    }
    // The claim makes the node ours on the node itself: the person is asked first, and nothing goes to it before.
    asked_text_ = text;
    asked_claim_ = true;
    shown_.stage = view::NodeAddStage::AskOwner;
    shown_.error = "";
    Show();
    return;
  }
  if (!commands_.add_link) {
    shown_.error = Tr("settings.node_relays.error.not_ready").c_str();
    Show();
    return;
  }
  // First without the word: a friend's node is added, and one whose certificate names this account comes back to be
  // asked. A link to a node of ours listed already, never asked, is asked as well.
  Run(
      [add = commands_.add_link, own_listed = commands_.own_listed, text]() -> Added {
        if (auto added = add(text, false); !added) {
          if (added.error().message == kAlreadyListed && own_listed && own_listed(text) == false) {
            return Error(kOwnerWordNeeded);
          }
          return added.error();
        }
        return KeyOfLink(text);
      },
      false, text);
}

void NodeAddPage::Mine(const bool yes) {
  if (work_.Busy() || shown_.stage != view::NodeAddStage::AskOwner) {
    return;
  }
  const std::string text = std::exchange(asked_text_, {});
  const bool claim = std::exchange(asked_claim_, false);
  if (!yes) {
    shown_.stage = view::NodeAddStage::Enter; // "No, don't add it": nothing is added, and the node heard nothing
    shown_.error = "";
    Show();
    return;
  }
  if (claim) {
    Run(
        [claim_node = commands_.claim, text]() -> Added {
          auto link = claim_node(text);
          if (!link) {
            return link.error();
          }
          return KeyOfLink(*link);
        },
        true, text);
    return;
  }
  // With the word. A node of ours listed already (this link's relay id and PeerId) takes the word as it is.
  Run(
      [add = commands_.add_link, own_listed = commands_.own_listed, confirm = commands_.confirm_owner,
       text]() -> Added {
        if (auto added = add(text, true); !added) {
          if (added.error().message != kAlreadyListed || !own_listed || !confirm || !own_listed(text).has_value()) {
            return added.error();
          }
          if (auto confirmed = confirm(KeyOfLink(text)); !confirmed) {
            return confirmed.error();
          }
        }
        return KeyOfLink(text);
      },
      false, text);
}

void NodeAddPage::Run(std::function<Added()> call, const bool claim, const std::string& text) {
  if (!call) {
    return;
  }
  shown_.draft = text.c_str();
  shown_.stage = claim ? view::NodeAddStage::Claiming : view::NodeAddStage::Checking;
  shown_.error = "";
  Show();
  work_.Run<Added>(std::move(call), [this, claim, text](Added added) {
    if (!added) {
      if (added.error().message == kOwnerWordNeeded) {
        asked_text_ = text; // nothing was written: asked, then added again with the answer
        asked_claim_ = false;
        shown_.stage = view::NodeAddStage::AskOwner;
        shown_.error = "";
        Show();
        return;
      }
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
  if (work_.Busy() || !app_.scan || shown_.stage != view::NodeAddStage::Enter) {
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
