// Me → My relays, its node relays (node-relay NR4): ours and the friends' we were invited to, each with its
// registration and its last poll; ours list who is invited; the delivery choice; invites waiting for the person.
#include "present/settings/NodeRelays.h"

#include "present/settings/MyRelays.h"
#include "i18n/LocalizationService.h"
#include "core/net/RelayLink.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace {

using pp::dude::present::NodeRelayFacts;
using pp::dude::present::RelayId;
using pp::dude::present::RelayRegistrationRecord;

constexpr int64_t kMarch1st2027 = 1803859200000; // 2027-03-01T00:00:00Z

void LoadLocales() {
#ifdef PP_BROWSER_ASSETS_DIR
  ASSERT_TRUE(pp::dude::present::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
#endif
  pp::dude::present::LocalizationService::Instance().SetPreferredLanguage("en");
}

RelayId IdOf(const uint8_t fill) {
  return RelayId::FromRaw(std::vector<uint8_t>(pp::core::kRelayIdBytes, fill)).value();
}

} // namespace

TEST(NodeRelaysTest, OursListsWhoIsInvitedAFriendsSaysWhose) {
  LoadLocales();
  NodeRelayFacts ours{
      .relay_id = IdOf(0x21),
      .ours = true,
      .registration = {.state = RelayRegistrationRecord::State::Registered, .expires_at = "2027-03-01T00:00:00.000Z"},
      .reach = NodeRelayFacts::Reach::Ok,
      .invitees = {{.account_id = "bobaccountid", .name = "Bob", .expires_at_ms = kMarch1st2027, .confirmed = true},
                   {.account_id = "carolaccountid", .expires_at_ms = kMarch1st2027}}};
  NodeRelayFacts friends{.relay_id = IdOf(0x22), .owner_name = "Ann", .reach = NodeRelayFacts::Reach::Failed};
  const pp::dude::present::NodeRelaysView view = pp::dude::present::NodeRelaysViewFor({ours, friends}, false, true);

  ASSERT_EQ(view.relays.size(), 2u);
  const pp::dude::present::NodeRelayRowView& mine = view.relays[0];
  EXPECT_EQ(mine.relay_id, IdOf(0x21).ToString());
  EXPECT_EQ(mine.label, "Your node (" + IdOf(0x21).ToString().substr(6, 8) + ")");
  EXPECT_EQ(mine.state, "Registered until 2027-03-01");
  EXPECT_EQ(mine.state_kind, "ok");
  EXPECT_EQ(mine.reach, "Reachable");
  EXPECT_TRUE(mine.can_invite);
  EXPECT_TRUE(mine.can_remove);
  ASSERT_EQ(mine.invitees.size(), 2u);
  EXPECT_EQ(mine.invitees[0].text, "Bob · invited until 2027-03-01");
  EXPECT_EQ(mine.invitees[1].text, "carolacc · waiting for their app to accept") << "no name: the id short";
  EXPECT_TRUE(mine.invitees[1].can_revoke);
  EXPECT_EQ(mine.invitees[0].revoke_question, "Bob can no longer get mail through your relays.")
      << "one node of ours: Revoke ends their invite to it";
  EXPECT_EQ(mine.invitees[1].revoke_question, "carolacc can no longer get mail through your relays.");

  const pp::dude::present::NodeRelayRowView& anns = view.relays[1];
  EXPECT_EQ(anns.label, "Ann's node");
  EXPECT_EQ(anns.state, "Registering…");
  EXPECT_TRUE(anns.reach_failed);
  EXPECT_FALSE(anns.can_invite) << "only the owner invites";
  EXPECT_TRUE(anns.can_remove);
}

// A priced relay that holds no paid time for us answers 402 (core's `payment`): not an error row but a payment to make
// (pp-specs PAYMENT.md, FL012); any other failure is still an error.
TEST(NodeRelaysTest, ARelayWaitingForAPaymentIsNoError) {
  LoadLocales();
  NodeRelayFacts friends{
      .relay_id = IdOf(0x22),
      .owner_name = "Ann",
      .registration = {.state = RelayRegistrationRecord::State::Failed, .reason = pp::core::kRegistrationPayment}};
  NodeRelayFacts refused{
      .relay_id = IdOf(0x23),
      .owner_name = "Bob",
      .registration = {.state = RelayRegistrationRecord::State::Failed, .reason = pp::core::kRegistrationRefused}};
  const pp::dude::present::NodeRelaysView view = pp::dude::present::NodeRelaysViewFor({friends, refused}, false, true);
  ASSERT_EQ(view.relays.size(), 2u);
  EXPECT_EQ(view.relays[0].state, "Waiting for a payment to this relay");
  EXPECT_EQ(view.relays[0].state_kind, "payment");
  EXPECT_EQ(view.relays[1].state_kind, "error");
}

// RevokeRelayInvites ends every invite of ours to the person, on each node of ours: with two of ours the question says
// so; a friend's node beside one of ours does not count.
TEST(NodeRelaysTest, WithTwoNodesOfOursRevokesQuestionSaysItEndsTheirInvitesToAll) {
  LoadLocales();
  const NodeRelayFacts ours{
      .relay_id = IdOf(0x21), .ours = true, .invitees = {{.account_id = "bobaccountid", .name = "Bob"}}};
  const NodeRelayFacts second{.relay_id = IdOf(0x23), .ours = true};
  const NodeRelayFacts friends{.relay_id = IdOf(0x22), .owner_name = "Ann"};
  EXPECT_EQ(pp::dude::present::NodeRelaysViewFor({ours, friends}, false, true).relays[0].invitees[0].revoke_question,
            "Bob can no longer get mail through your relays.");
  EXPECT_EQ(pp::dude::present::NodeRelaysViewFor({ours, second}, false, true).relays[0].invitees[0].revoke_question,
            "This ends Bob's invites to all your nodes. Bob can no longer get mail through any of them.");
}

TEST(NodeRelaysTest, OnlyTheMainDeviceChangesThemAndAddsUpToFour) {
  LoadLocales();
  const NodeRelayFacts ours{.relay_id = IdOf(0x21), .ours = true, .invitees = {{.account_id = "bobaccountid"}}};
  const pp::dude::present::NodeRelaysView shown = pp::dude::present::NodeRelaysViewFor({ours}, true, false);
  EXPECT_FALSE(shown.can_add);
  EXPECT_FALSE(shown.can_change_delivery);
  EXPECT_TRUE(shown.delivery_all) << "the choice shows on every device";
  EXPECT_FALSE(shown.relays[0].can_remove);
  EXPECT_FALSE(shown.relays[0].can_invite);
  EXPECT_FALSE(shown.relays[0].invitees[0].can_revoke);

  EXPECT_TRUE(pp::dude::present::NodeRelaysViewFor({ours, ours, ours}, false, true).can_add);
  EXPECT_FALSE(pp::dude::present::NodeRelaysViewFor({ours, ours, ours, ours}, false, true).can_add)
      << "the card's bound";
}

TEST(NodeRelaysTest, AnInviteWaitingSaysWhoAndUntilWhen) {
  LoadLocales();
  const auto views = pp::dude::present::PendingRelayInvitesViewFor({{.relay_id = IdOf(0x22),
                                                                     .from_account_id = "annaccountid",
                                                                     .from_name = "Ann",
                                                                     .expires_at_ms = kMarch1st2027}});
  ASSERT_EQ(views.size(), 1u);
  EXPECT_EQ(views[0].relay_id, IdOf(0x22).ToString());
  EXPECT_EQ(views[0].from_account_id, "annaccountid");
  EXPECT_EQ(views[0].text, "Ann invited you to their relay");
  EXPECT_EQ(views[0].until, "Valid until 2027-03-01");
}

// A node's link with `relays` (pp-specs LINK.md; first-loop fl3), and a new node's claim code (CLAIM.md's example).
const std::string kLinkWithRelays =
    "pp-relay-v1:"
    "eyJwZWVyX2lkIjoiUW1aSzV6TU1LZXRkQzYxVlhSbWRuUnhuVmhiZmplclBnQ2J5bzFhWmlveXVVNyIsInJlbGF5X2lkIjoicmVsYXk6SHRPMkNxSn"
    "Z5Nl"
    "pWcVYtbzNBcWxmYVh3LS1YSy1kRlM0WnFRZGd6TS1hayIsInJlbGF5cyI6WyJRbVhzcXBTR0pCdzNjNm56UVQ0b2lmdGI3dWNtRXI5M3RmaTNRc2pS"
    "TFBE"
    "empSIiwiUW1VQkV2bzhqcGJVbUJtSG9vaFJXb3M3b0NiZmp1dk1pUlVhbVZpRXN5QlU1NyJdLCJhZGRycyI6WyIvaXA0LzE5Mi4xNjguMS4yMC91ZH"
    "AvND"
    "AwMS9xdWljLXYxL3AycC9RbVpLNXpNTUtldGRDNjFWWFJtZG5SeG5WaGJmamVyUGdDYnlvMWFaaW95dVU3Il19";
const std::string kClaimCode =
    "pp-node-claim-v1:"
    "eyJwZWVyX2lkIjoiUW1aSzV6TU1LZXRkQzYxVlhSbWRuUnhuVmhiZmplclBnQ2J5bzFhWmlveXVVNyIsInNlY3JldCI6InEzVmIweE0yY1lwOE40ZE"
    "tl"
    "N1RnV0EiLCJhZGRycyI6WyIvaXA0LzE5Mi4xNjguMS4yMC91ZHAvMTg1MTcvYWRwLzIvcDJwL1FtWks1ek1NS2V0ZEM2MVZYUm1kblJ4blZoYmZqZX"
    "JQ"
    "Z0NieW8xYVppb3l1VTciXX0";

// What the one Add field holds picks the add (ON003, ON007): a claim code is claimed, a node's link added as a node
// relay (with `relays` or not), anything else is an https relay's link; each is found inside pasted words.
TEST(NodeRelaysTest, TheAddFieldTellsAClaimCodeANodesLinkAndAnHttpsOneApart) {
  using pp::dude::present::RelayAddKind;
  EXPECT_EQ(pp::dude::present::RelayAddKindOf("pp-relay-v1:{\"p\":\"Qm…\"}"), RelayAddKind::kNodeLink);
  EXPECT_EQ(pp::dude::present::RelayAddKindOf("Use my relay: pp-relay-v1:{\"p\":\"Qm…\"}"), RelayAddKind::kNodeLink)
      << "found in pasted text";
  EXPECT_EQ(pp::dude::present::RelayAddKindOf(kLinkWithRelays), RelayAddKind::kNodeLink);
  EXPECT_EQ(pp::dude::present::RelayAddKindOf(kClaimCode), RelayAddKind::kNodeClaim);
  EXPECT_EQ(pp::dude::present::RelayAddKindOf("My node says: " + kClaimCode + " (30 minutes)"),
            RelayAddKind::kNodeClaim);
  EXPECT_EQ(pp::dude::present::RelayAddKindOf(kClaimCode + " " + kLinkWithRelays), RelayAddKind::kNodeClaim)
      << "the first one";
  EXPECT_EQ(pp::dude::present::RelayAddKindOf(kLinkWithRelays + " " + kClaimCode), RelayAddKind::kNodeLink)
      << "the first one";
  EXPECT_EQ(pp::dude::present::RelayAddKindOf("https://relay.example.org#relay:abc"), RelayAddKind::kHttps);
  EXPECT_EQ(pp::dude::present::RelayAddKindOf(""), RelayAddKind::kHttps);
}

// A link with `relays` reads whole with the pinned reader (the add hands the text to the engine unchanged).
TEST(NodeRelaysTest, ALinkWithRelaysReads) {
  const auto link = pp::core::FindRelayLink("Here: " + kLinkWithRelays);
  ASSERT_TRUE(static_cast<bool>(link)) << link.error().message;
  EXPECT_EQ(link->peer_id, "QmZK5zMMKetdC61VXRmdnRxnVhbfjerPgCbyo1aZioyuU7");
  EXPECT_EQ(link->relay_id.ToString(), "relay:HtO2CqJvy6ZVqV-o3AqlfaXw--XK-dFS4ZqQdgzM-ak");
  EXPECT_EQ(link->relays, (std::vector<std::string>{"QmXsqpSGJBw3c6nzQT4oiftb7ucmEr93tfi3QsjRLPDzjR",
                                                    "QmUBEvo8jpbUmBmHoohRWos7oCbfjuvMiRUamViEsyBU57"}));
  ASSERT_EQ(link->addrs.size(), 1u);
}

TEST(NodeRelaysTest, NodeRelayRefusalsAreInWords) {
  LoadLocales();
  for (const char* code : {"relay_link_unreadable", "relay_needs_app_upgrade", "relay_not_ours", "relay_invite_none",
                           "relay_invitee_not_a_contact"}) {
    const std::string text = pp::dude::present::MyRelaysFailureText(pp::Error(code));
    EXPECT_NE(text, code);
    EXPECT_EQ(text.find("settings."), std::string::npos) << code;
  }
}

// own-node-screens on1: the facade's list (NodeRelays(), RelayInvitesIssued() for ours) as the page's facts, by the
// names this device shows.
TEST(NodeRelaysTest, TheFacadesListBecomesThePagesFactsByTheNamesThisDeviceShows) {
  LoadLocales();
  const auto name_of = [](const std::string& account_id) -> std::string {
    return account_id == "annaccountid" ? "Ann" : account_id == "bobaccountid" ? "Bob" : "";
  };
  pp::dude::present::NodeRelayStatus ours{
      .relay_id = IdOf(0x21),
      .ours = true,
      .owner = "meaccountid",
      .registration = {.state = RelayRegistrationRecord::State::Registered, .expires_at = "2027-03-01T00:00:00.000Z"},
      .polled = true,
      .reachable = true};
  const std::vector<pp::dude::present::IssuedInvite> issued = {
      {.invitee_account_id = "bobaccountid", .expires_at = kMarch1st2027, .confirmed = true},
      {.invitee_account_id = "carolaccountid", .expires_at = kMarch1st2027}};
  const NodeRelayFacts mine = pp::dude::present::NodeRelayFactsFor(ours, issued, name_of);
  EXPECT_EQ(mine.relay_id, IdOf(0x21));
  EXPECT_TRUE(mine.ours);
  EXPECT_TRUE(mine.owner_name.empty()) << "ours: no owner's name";
  EXPECT_EQ(mine.registration.state, RelayRegistrationRecord::State::Registered);
  EXPECT_EQ(mine.reach, NodeRelayFacts::Reach::Ok);
  ASSERT_EQ(mine.invitees.size(), 2u);
  EXPECT_EQ(mine.invitees[0].account_id, "bobaccountid");
  EXPECT_EQ(mine.invitees[0].name, "Bob");
  EXPECT_EQ(mine.invitees[0].expires_at_ms, kMarch1st2027);
  EXPECT_TRUE(mine.invitees[0].confirmed);
  EXPECT_EQ(mine.invitees[1].name, "") << "no name here: the view shows the id short";
  EXPECT_FALSE(mine.invitees[1].confirmed);

  const pp::dude::present::NodeRelayStatus anns{.relay_id = IdOf(0x22), .owner = "annaccountid", .polled = true};
  const NodeRelayFacts friends = pp::dude::present::NodeRelayFactsFor(anns, {}, name_of);
  EXPECT_FALSE(friends.ours);
  EXPECT_EQ(friends.owner_name, "Ann");
  EXPECT_EQ(friends.reach, NodeRelayFacts::Reach::Failed) << "polled, and its last poll failed";

  const pp::dude::present::NodeRelayStatus strangers{.relay_id = IdOf(0x23), .owner = "daveaccountid"};
  const NodeRelayFacts unnamed = pp::dude::present::NodeRelayFactsFor(strangers, {}, name_of);
  EXPECT_EQ(unnamed.owner_name, "daveacco") << "no name on this device: the owner's Account ID short";
  EXPECT_EQ(unnamed.reach, NodeRelayFacts::Reach::Unknown) << "not polled yet: nothing said";

  // Through the view: whose it is, its state and reach in words.
  const pp::dude::present::NodeRelaysView view =
      pp::dude::present::NodeRelaysViewFor({mine, friends, unnamed}, false, true);
  ASSERT_EQ(view.relays.size(), 3u);
  EXPECT_EQ(view.relays[0].state, "Registered until 2027-03-01");
  EXPECT_EQ(view.relays[0].reach, "Reachable");
  EXPECT_EQ(view.relays[1].label, "Ann's node");
  EXPECT_EQ(view.relays[1].reach, "Couldn't reach it");
  EXPECT_EQ(view.relays[2].label, "daveacco's node");
  EXPECT_EQ(view.relays[2].reach, "");
}

// Every refusal a node relay change can come back with is worded: the engine's codes (NodeRelaysWorkflow, RelayInvites,
// the list's own), its few plain messages, and anything else (a node that did not answer a revoke, a file not written)
// as one general line. No raw code or engine message reaches the page.
TEST(NodeRelaysTest, EveryNodeRelayRefusalIsInWordsAndNothingElseShowsRaw) {
  LoadLocales();
  EXPECT_EQ(pp::dude::present::MyRelaysFailureText(pp::Error("relay_not_listed")),
            "This relay is no longer in your list.");
  for (const char* code :
       {"relay_link_unreadable", "relay_unreachable", "relay_identity_unavailable", "relay_needs_app_upgrade",
        "relay_not_ours", "relay_invite_none", "relay_invitee_not_a_contact", "relay_list_not_applied",
        "relay_list_not_main_device", "relay_already_listed", "relay_list_full", "relay_not_listed",
        "Messaging is not ready", "a node relay names its relay id and PeerId",
        "our_node_relays.json is a newer app's: not changed", "relay invite: no relay to tell", "relay_list_closed",
        "relay_list_newer_app", "amp: dial timed out"}) {
    const std::string text = pp::dude::present::NodeRelayFailureText(pp::Error(code));
    EXPECT_NE(text, code);
    EXPECT_FALSE(text.empty()) << code;
    EXPECT_EQ(text.find("settings."), std::string::npos) << code;
    EXPECT_EQ(text.find("relay_"), std::string::npos) << code;
  }
  EXPECT_EQ(pp::dude::present::NodeRelayFailureText(pp::Error("relay_not_ours")),
            pp::dude::present::MyRelaysFailureText(pp::Error("relay_not_ours")))
      << "the codes in My relays' words";
  EXPECT_EQ(pp::dude::present::NodeRelayFailureText(pp::Error("Messaging is not ready")),
            "Not connected yet. Try again in a moment.");
  // pp-cpp-comms v0.33.0 gives codes where an earlier pin gave these messages: the same words either way.
  EXPECT_EQ(pp::dude::present::NodeRelayFailureText(pp::Error("relay_list_closed")),
            pp::dude::present::NodeRelayFailureText(pp::Error("Messaging is not ready")));
  EXPECT_EQ(pp::dude::present::NodeRelayFailureText(pp::Error("relay_link_unreadable")),
            pp::dude::present::NodeRelayFailureText(pp::Error("a node relay names its relay id and PeerId")));
  EXPECT_EQ(pp::dude::present::NodeRelayFailureText(pp::Error("relay_list_newer_app")),
            pp::dude::present::NodeRelayFailureText(pp::Error("our_node_relays.json is a newer app's: not changed")));
  EXPECT_EQ(pp::dude::present::NodeRelayFailureText(pp::Error("amp: dial timed out")),
            "That didn't work. Check that the node is on and reachable, then try again.");
}
