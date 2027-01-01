// The node relays' helpers (node-relay NR4): an add field's text by its kind, the facade's list as facts by the names
// this device shows, and every refusal in words. The pages' own words are present/nodes' (node_fill_test).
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
      {.invitee_account_id = "bobaccountid", .expires_at = kMarch1st2027, .joined = true},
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
  EXPECT_TRUE(mine.invitees[0].joined);
  EXPECT_EQ(mine.invitees[1].name, "") << "no name here: the view shows the id short";
  EXPECT_FALSE(mine.invitees[1].joined);

  const pp::dude::present::NodeRelayStatus anns{.relay_id = IdOf(0x22), .owner = "annaccountid", .polled = true};
  const NodeRelayFacts friends = pp::dude::present::NodeRelayFactsFor(anns, {}, name_of);
  EXPECT_FALSE(friends.ours);
  EXPECT_EQ(friends.owner_name, "Ann");
  EXPECT_EQ(friends.reach, NodeRelayFacts::Reach::Failed) << "polled, and its last poll failed";

  const pp::dude::present::NodeRelayStatus strangers{.relay_id = IdOf(0x23), .owner = "daveaccountid"};
  const NodeRelayFacts unnamed = pp::dude::present::NodeRelayFactsFor(strangers, {}, name_of);
  EXPECT_EQ(unnamed.owner_name, "daveacco") << "no name on this device: the owner's Account ID short";
  EXPECT_EQ(unnamed.reach, NodeRelayFacts::Reach::Unknown) << "not polled yet: nothing said";
}

// Every refusal a node relay change can come back with is worded: the engine's codes (NodeRelaysWorkflow, RelayInvites,
// the list's own), its few plain messages, and anything else (a node that did not answer a revoke, a file not written)
// as one general line. No raw code or engine message reaches the page.
TEST(NodeRelaysTest, EveryNodeRelayRefusalIsInWordsAndNothingElseShowsRaw) {
  LoadLocales();
  EXPECT_EQ(pp::dude::present::MyRelaysFailureText(pp::Error("relay_not_listed")),
            "This relay is no longer in your list.");
  for (const char* code : {"relay_link_unreadable",
                           "relay_unreachable",
                           "relay_identity_unavailable",
                           "relay_needs_app_upgrade",
                           "relay_not_ours",
                           "relay_invite_none",
                           "relay_invitee_not_a_contact",
                           "relay_list_not_applied",
                           "relay_list_not_main_device",
                           "relay_already_listed",
                           "relay_list_full",
                           "relay_not_listed",
                           "Messaging is not ready",
                           "a node relay names its relay id and PeerId",
                           "our_node_relays.json is a newer app's: not changed",
                           "relay invite: no relay to tell",
                           "relay_list_closed",
                           "relay_list_newer_app",
                           "relay_owner_word_needed",
                           "relay_revoke_under_way",
                           "amp: dial timed out"}) {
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
  EXPECT_NE(pp::dude::present::NodeRelayFailureText(pp::Error("relay_owner_word_needed")),
            pp::dude::present::NodeRelayFailureText(pp::Error("relay invite: no relay to tell")))
      << "a node naming this account says where to add it, not the general line";
  EXPECT_NE(pp::dude::present::NodeRelayFailureText(pp::Error("relay_revoke_under_way")),
            pp::dude::present::NodeRelayFailureText(pp::Error("amp: dial timed out")))
      << "an invite held for an earlier removal says so, not the general line";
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
