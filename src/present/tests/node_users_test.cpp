// The avatar mark of someone who receives on a node, their own or a friend's: only what their kept card says.
#include "present/NodeUsers.h"

#include <gtest/gtest.h>
#include "core/people/types/DirectoryJson.h"

namespace pp::dude::present {
namespace {

AccountCard CardWith(std::vector<uint8_t> amp_relays_value) {
  AccountCard card;
  auto ext = pp::ExtArea::FromEntries({{.type = kCardAmpRelaysEntry, .value = std::move(amp_relays_value)}});
  EXPECT_TRUE(ext);
  if (ext) {
    card.ext = std::move(*ext);
  }
  return card;
}

TEST(NodeUsersTest, ACardThatListsANodeSaysSo) {
  EXPECT_FALSE(CardListsANode(AccountCard{})) << "no amp_relays entry: the service's relays only";
  EXPECT_FALSE(CardListsANode(CardWith({}))) << "an empty value lists nothing";
  EXPECT_FALSE(CardListsANode(CardWith({0}))) << "n = 0 lists nothing";
  EXPECT_TRUE(CardListsANode(CardWith({1}))) << "one node, whoever runs it";
}

TEST(NodeUsersTest, OnlyAKeptCardCountsAndEachAnswerIsRememberedAMinute) {
  int reads = 0;
  std::optional<PeerCardRecord> kept;
  int64_t now = 1000;
  NodeUsers users(
      [&](const std::string&) {
        ++reads;
        return kept;
      },
      [&]() { return now; });
  EXPECT_FALSE(users.UsesNode("")) << "no account: no read";
  EXPECT_EQ(reads, 0);
  EXPECT_FALSE(users.UsesNode("account:a")) << "no card kept";
  kept = PeerCardRecord{};
  kept->newest_card = CardWith({1});
  EXPECT_FALSE(users.UsesNode("account:a")) << "remembered: the lists redraw often";
  EXPECT_EQ(reads, 1);
  now += NodeUsers::kRememberMs;
  EXPECT_TRUE(users.UsesNode("account:a")) << "read again after a minute";
  EXPECT_EQ(reads, 2);
}

TEST(NodeUsersTest, ADirectChatNamesItsAccountAndNothingElseDoes) {
  Thread direct;
  direct.kind = ThreadKind::Direct;
  direct.peer_identity_kind = ContactIdKindToString(mesh::ContactIdKind::Account);
  direct.peer_identity_value = "account:a";
  EXPECT_EQ(DirectChatAccount(direct), "account:a");
  Thread by_peer = direct;
  by_peer.peer_identity_kind = ContactIdKindToString(mesh::ContactIdKind::PeerId);
  EXPECT_EQ(DirectChatAccount(by_peer), "") << "a chat known by PeerId only";
  Thread group = direct;
  group.kind = ThreadKind::Group;
  EXPECT_EQ(DirectChatAccount(group), "");
}

} // namespace
} // namespace pp::dude::present
