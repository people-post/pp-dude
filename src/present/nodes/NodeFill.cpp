#include "present/nodes/NodeFill.h"

#include "present/settings/MyRelays.h"
#include "i18n/LocalizationService.h"
#include "core/people/AvatarGlyph.h"

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

using view::StatusTone;

/** An account as the page names it: its name, else its Account ID short. */
std::string Who(const std::string& name, const std::string& account_id) {
  return name.empty() ? account_id.substr(0, 8) : name;
}

view::NodeFace PersonFace(const std::string& name, const std::string& account_id, const bool mark) {
  const core::AvatarGlyph glyph = core::MakeAvatarGlyph(name, account_id);
  return view::NodeFace{.letter = glyph.letter.c_str(), .tone = glyph.tone, .mark = mark};
}

/** A line with how many people the node serves after it: "Answering · 3 people". */
std::string WithPeople(const std::string& state, const size_t people) {
  if (people == 0) {
    return state;
  }
  return people == 1 ? Tr("nodes.line.with_person", {{"state", state}})
                     : Tr("nodes.line.with_people", {{"state", state}, {"count", std::to_string(people)}});
}

/** The registration and reach of a node in a few words, and its tone: what is wrong first. */
std::pair<std::string, StatusTone> StateOf(const NodeRelayFacts& facts) {
  if (facts.reach == NodeRelayFacts::Reach::Failed) {
    return {Tr("nodes.line.not_answering"), StatusTone::Problem};
  }
  const RelayStateText state = MyRelayStateFor(facts.registration, false);
  if (state.kind == "error") {
    return {state.text, StatusTone::Problem};
  }
  if (state.kind == "pending" || facts.registration.state == RelayRegistrationRecord::State::NotRegistered) {
    return {Tr("settings.relays.state.registering"), StatusTone::Pending};
  }
  if (state.kind == "payment") {
    return {state.text, StatusTone::Attention};
  }
  return {facts.reach == NodeRelayFacts::Reach::Ok ? Tr("nodes.line.answering") : state.text, StatusTone::Ok};
}

bool AsksAPrice(const NodeRelayPayment& payment) {
  return payment.offer && payment.offer->price_minor > 0;
}

StatusTone PayTone(const NodeRelayPayment& payment, const int64_t now_ms) {
  if (payment.outcome != RelayPayQuoteOutcome::kAnswered) {
    return StatusTone::Problem;
  }
  if (NodePaymentDue(payment, now_ms)) {
    return StatusTone::Attention;
  }
  const RelayPayQuote& quote = payment.quote;
  if (quote.paid_until > now_ms || quote.admitted_until > now_ms || quote.state == RelayPayState::kFree ||
      !AsksAPrice(payment)) {
    return StatusTone::Ok;
  }
  return StatusTone::Pending;
}

const NodeRelayFacts* RelayByKey(const NodesFacts& facts, const std::string& key) {
  const auto found = std::find_if(facts.relays.begin(), facts.relays.end(),
                                  [&key](const NodeRelayFacts& relay) { return relay.relay_id.ToString() == key; });
  return found == facts.relays.end() ? nullptr : &*found;
}

const PendingRelayInviteFacts* InviteByKey(const NodesFacts& facts, const std::string& key) {
  const auto found =
      std::find_if(facts.pending.begin(), facts.pending.end(),
                   [&key](const PendingRelayInviteFacts& invite) { return invite.relay_id.ToString() == key; });
  return found == facts.pending.end() ? nullptr : &*found;
}

size_t OursCount(const NodesFacts& facts) {
  return static_cast<size_t>(
      std::count_if(facts.relays.begin(), facts.relays.end(), [](const NodeRelayFacts& relay) { return relay.ours; }));
}

const NodeRelayPayment* LastPayFor(const LastPayByNode& last_pay, const std::string& key) {
  const auto found = last_pay.find(key);
  return found == last_pay.end() ? nullptr : &found->second;
}

} // namespace

bool NodePaymentDue(const NodeRelayPayment& payment, const int64_t now_ms) {
  if (payment.outcome != RelayPayQuoteOutcome::kAnswered) {
    return false; // the node didn't say: nothing is asked of the person for it
  }
  if (!payment.request_text.empty()) {
    return true;
  }
  const RelayPayQuote& quote = payment.quote;
  return AsksAPrice(payment) && quote.state != RelayPayState::kFree && quote.paid_until <= now_ms &&
         quote.admitted_until <= now_ms;
}

std::string NodeTitleFor(const NodeRelayFacts& facts, const size_t ours_count) {
  if (facts.ours) {
    return ours_count > 1 ? Tr("settings.node_relays.label.ours",
                               {{"id", facts.relay_id.ToString().substr(6, 8)}}) // past "relay:"
                          : Tr("nodes.title.ours");
  }
  return Tr("settings.node_relays.label.friends",
            {{"name", facts.owner_name.empty() ? facts.relay_id.ToString().substr(6, 8) : facts.owner_name}});
}

view::NodeRow NodeRowFor(const NodeRelayFacts& facts, const size_t ours_count, const NodeRelayPayment* last_pay,
                         const int64_t now_ms) {
  view::NodeRow row{.key = facts.relay_id.ToString(), .title = NodeTitleFor(facts, ours_count).c_str()};
  auto [state, tone] = StateOf(facts);
  if (facts.ours) {
    row.line = WithPeople(state, facts.invitees.size()).c_str();
    row.tone = tone;
    row.face = view::NodeFace{.node_glyph = true};
    return row;
  }
  row.face = PersonFace(facts.owner_name, facts.owner_account_id, true);
  // A friend's node: what is wrong with it first, then what is paid.
  if (tone == StatusTone::Problem || !last_pay) {
    row.line = state.c_str();
    row.tone = tone;
    return row;
  }
  const RelayPayQuote& quote = last_pay->quote;
  if (NodePaymentDue(*last_pay, now_ms)) {
    row.line = (quote.paid_until > 0 ? Tr("nodes.line.paid_ended") : Tr("nodes.line.not_paid")).c_str();
    row.tone = StatusTone::Attention;
    row.chip = Tr("nodes.chip.payment_due").c_str();
  } else if (quote.paid_until > now_ms) {
    row.line = Tr("nodes.line.paid_until", {{"date", NodeRelayDay(quote.paid_until)}}).c_str();
    row.tone = StatusTone::Ok;
  } else if (quote.admitted_until > now_ms) {
    row.line = Tr("nodes.line.paid_until", {{"date", NodeRelayDay(quote.admitted_until)}}).c_str();
    row.tone = StatusTone::Ok;
  } else {
    row.line = state.c_str();
    row.tone = tone;
  }
  return row;
}

view::NodeRow InvitedNodeRowFor(const PendingRelayInviteFacts& invite) {
  const std::string who = Who(invite.from_name, invite.from_account_id);
  return view::NodeRow{.key = invite.relay_id.ToString(),
                       .title = Tr("settings.node_relays.label.friends", {{"name", who}}).c_str(),
                       .line = Tr("nodes.line.invited", {{"date", NodeRelayDay(invite.expires_at_ms)}}).c_str(),
                       .tone = StatusTone::Attention,
                       .chip = Tr("nodes.chip.answer").c_str(),
                       .face = PersonFace(invite.from_name, invite.from_account_id, true)};
}

view::NodesShown NodesShownFor(const NodesFacts& facts, const LastPayByNode& last_pay, const int64_t now_ms) {
  view::NodesShown shown{.shown = true};
  const size_t ours = OursCount(facts);
  for (const PendingRelayInviteFacts& invite : facts.pending) {
    shown.used.push_back(InvitedNodeRowFor(invite));
    ++shown.badge;
  }
  for (const NodeRelayFacts& relay : facts.relays) {
    const NodeRelayPayment* pay = relay.ours ? nullptr : LastPayFor(last_pay, relay.relay_id.ToString());
    view::NodeRow row = NodeRowFor(relay, ours, pay, now_ms);
    if (relay.ours) {
      shown.mine.push_back(std::move(row));
      continue;
    }
    if (pay && NodePaymentDue(*pay, now_ms)) {
      ++shown.badge;
    }
    shown.used.push_back(std::move(row));
  }
  // The card's amp_relays bound (pp-specs CARD_ENTRIES.md): four node relays, ours and friends' together.
  constexpr size_t kMaxNodeRelays = 4;
  shown.can_add = facts.editable && facts.relays.size() < kMaxNodeRelays;
  if (facts.key_without_backup) {
    shown.note = Tr("settings.node_relays.key_no_backup").c_str();
  }
  return shown;
}

view::NodeTerms NodeTermsFor(const RelayOffersAnswer& answer, const std::optional<RelayOffer>& offer,
                             const int64_t now_ms) {
  const RelayTermsView terms = RelayTermsViewFor(answer, offer, now_ms);
  const std::string price = RelayOfferPriceText(offer);
  return view::NodeTerms{
      .price = price.c_str(),
      .mailbox = terms.mailbox.c_str(),
      .store = terms.store.c_str(),
      .grace = terms.grace.c_str(),
      .end = terms.end.c_str(),
      .summary =
          (terms.mailbox.empty() ? price : Tr("nodes.terms.summary", {{"price", price}, {"mailbox", terms.mailbox}}))
              .c_str()};
}

view::NodePerson InviteePersonFor(const NodeRelayInviteeFacts& invitee, const bool editable) {
  const std::string who = Who(invitee.name, invitee.account_id);
  return view::NodePerson{
      .account = invitee.account_id,
      .name = who.c_str(),
      .line = (invitee.joined ? Tr("nodes.person.joined_until", {{"date", NodeRelayDay(invitee.expires_at_ms)}})
                              : Tr("nodes.person.waiting"))
                  .c_str(),
      .tone = invitee.joined ? StatusTone::Ok : StatusTone::Pending,
      .face = PersonFace(invitee.name, invitee.account_id, false),
      .can_message = true,
      .can_remove = editable,
  };
}

view::NodePerson OwnerPersonFor(const std::string& account_id, const std::string& name) {
  return view::NodePerson{.account = account_id,
                          .name = Who(name, account_id).c_str(),
                          .line = Tr("nodes.person.owner").c_str(),
                          .face = PersonFace(name, account_id, false),
                          .can_message = !account_id.empty()};
}

view::PayRequestView PayRequestFor(const NodeRelayPayment& payment, const std::string& node_title, const int64_t now_ms,
                                   const bool can_open_wallet) {
  const RelayPayView pay = RelayPayViewFor(payment, now_ms);
  view::PayRequestView view{.before = pay.pay_before.c_str(),
                            .request = pay.request_text.c_str(),
                            .state = pay.state.c_str(),
                            .tone = PayTone(payment, now_ms)};
  if (pay.request_text.empty()) {
    return view; // nothing to pay: the state says why
  }
  const RelayPayQuote& quote = payment.quote;
  const uint64_t paid = quote.received + quote.seen;
  view.amount = RelayCreditsText(quote.amount > paid ? quote.amount - paid : 0).c_str();
  view.for_line =
      (quote.periods == 1 ? Tr("nodes.pay.for.one", {{"node", node_title}})
                          : Tr("nodes.pay.for", {{"node", node_title}, {"periods", std::to_string(quote.periods)}}))
          .c_str();
  view.account = Tr("nodes.pay.account", {{"account", std::to_string(quote.pay_to)}}).c_str();
  view.network = Tr("nodes.pay.network", {{"network", quote.network}}).c_str();
  view.can_open_wallet = can_open_wallet;
  return view;
}

view::PayRequestView PayRequestRefused(const Error& error) {
  return view::PayRequestView{.state = RelayPaymentFailureText(error).c_str(), .tone = StatusTone::Problem};
}

std::optional<view::NodePageShown> NodePageFor(const NodesFacts& facts, const std::string& key,
                                               const NodePageFacts& page, const int64_t now_ms) {
  const NodeRelayFacts* relay = RelayByKey(facts, key);
  const PendingRelayInviteFacts* invite = relay ? nullptr : InviteByKey(facts, key);
  if (!relay && !invite) {
    return std::nullopt;
  }
  view::NodePageShown shown;
  shown.read_only = !facts.editable;
  if (page.offers) {
    const std::optional<RelayOffer> offer =
        page.last_pay && page.last_pay->offer ? page.last_pay->offer : FriendsOffer(page.offers->offers);
    // Ours: what the node keeps itself (RelayTermsViewFor with no offer); a friend's: the offer, within it.
    shown.terms = relay && relay->ours ? NodeTermsFor(*page.offers, std::nullopt, now_ms)
                                       : NodeTermsFor(*page.offers, offer, now_ms);
    if (relay && relay->ours) {
      shown.terms.price = RelayOfferPriceText(offer).c_str(); // what friends pay, beside what it keeps
    }
  }
  if (invite) {
    shown.role = view::NodeRole::Friend;
    shown.head = InvitedNodeRowFor(*invite);
    shown.owner = OwnerPersonFor(invite->from_account_id, invite->from_name);
    shown.you_line = Tr("nodes.you.invited").c_str();
    shown.you_tone = StatusTone::Attention;
    shown.can_answer = facts.editable;
    shown.can_pay = true; // the price before Join: the hub quotes on the invite it holds
    return shown;
  }
  shown.head = NodeRowFor(*relay, OursCount(facts), relay->ours ? nullptr : page.last_pay, now_ms);
  if (relay->ours) {
    shown.role = view::NodeRole::Owner;
    for (const NodeRelayInviteeFacts& invitee : relay->invitees) {
      shown.people.push_back(InviteePersonFor(invitee, facts.editable));
    }
    shown.can_invite = facts.editable;
    shown.can_price = facts.editable;
    shown.can_share = page.can_share_link;
    shown.can_end = facts.editable;
    shown.can_remove = facts.editable;
    return shown;
  }
  shown.role = view::NodeRole::Friend;
  shown.owner = OwnerPersonFor(relay->owner_account_id, relay->owner_name);
  shown.you_line = shown.head.line;
  shown.you_tone = shown.head.tone;
  // Pay quotes and shows a request and changes no record of the account: every device may (ND005).
  shown.can_pay = true;
  shown.can_leave = facts.editable;
  return shown;
}

} // namespace pp::dude::present
