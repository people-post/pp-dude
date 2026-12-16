// own-node-screens on3: a message a node relay carried says whose node — "Via your node", "Via Ann's node", or "Via a
// node" once that node is no longer in our list; nothing for an https relay or a message no relay carried.
#include "feature/presenters/ViaNode.h"
#include "foundation/i18n/LocalizationService.h"

#include <gtest/gtest.h>

using namespace pbr;

namespace {

const std::string kOurs = "node-relay:01";
const std::string kAnns = "node-relay:02";
const std::string kGone = "node-relay:03";
const std::string kHttps = "https://relay.example";

std::vector<NodeRelayStatus> Nodes() {
  return {NodeRelayStatus{.key = kOurs, .ours = true, .owner = "acct:me"},
          NodeRelayStatus{.key = kAnns, .ours = false, .owner = "acct:ann"}};
}

std::string NameOf(const std::string& account_id) {
  return account_id == "acct:ann" ? "Ann" : std::string();
}

class ViaNodeTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en"); // not the machine's language
  }
};

} // namespace

TEST_F(ViaNodeTest, OnlyANodeRelaysKeyHasSomethingToSay) {
  EXPECT_FALSE(CarriedByNodeRelay({}));
  EXPECT_FALSE(CarriedByNodeRelay({kHttps}));
  EXPECT_TRUE(CarriedByNodeRelay({kHttps, kGone}));
  EXPECT_EQ(ViaNodeOf({}, Nodes()).kind, ViaNode::Kind::None);
  EXPECT_EQ(ViaNodeOf({kHttps}, Nodes()).kind, ViaNode::Kind::None);
  EXPECT_EQ(ViaNodeText(ViaNodeOf({kHttps}, Nodes()), NameOf), "");
}

TEST_F(ViaNodeTest, OurNodeSaysYourNode) {
  const ViaNode via = ViaNodeOf({kHttps, kOurs}, Nodes());
  EXPECT_EQ(via, (ViaNode{ViaNode::Kind::Ours, {}}));
  EXPECT_EQ(ViaNodeText(via, NameOf), "Via your node");
}

TEST_F(ViaNodeTest, AnotherAccountsNodeSaysWhose) {
  const ViaNode via = ViaNodeOf({kAnns}, Nodes());
  EXPECT_EQ(via, (ViaNode{ViaNode::Kind::Others, "acct:ann"}));
  EXPECT_EQ(ViaNodeText(via, NameOf), "Via Ann's node");
  EXPECT_EQ(ViaNodeText(ViaNode{ViaNode::Kind::Others, "acct:nameless"}, NameOf), "Via a node")
      << "no name to give: no empty name in the words";
}

TEST_F(ViaNodeTest, ANodeNoLongerListedSaysANode) {
  EXPECT_EQ(ViaNodeOf({kGone}, Nodes()).kind, ViaNode::Kind::Unknown);
  EXPECT_EQ(ViaNodeOf({kOurs}, {}).kind, ViaNode::Kind::Unknown) << "the list is all we know";
  EXPECT_EQ(ViaNodeText(ViaNodeOf({kGone}, Nodes()), NameOf), "Via a node");
}

TEST_F(ViaNodeTest, OursComesFirstThenAnothersThenOneNotListed) {
  EXPECT_EQ(ViaNodeOf({kGone, kAnns, kOurs}, Nodes()).kind, ViaNode::Kind::Ours);
  EXPECT_EQ(ViaNodeOf({kGone, kAnns}, Nodes()).kind, ViaNode::Kind::Others);
  EXPECT_EQ(ViaNodeOf({kAnns, kGone}, Nodes()).kind, ViaNode::Kind::Others);
}

TEST_F(ViaNodeTest, ChineseWordsFollowTheLocale) {
  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(ViaNodeText(ViaNode{ViaNode::Kind::Ours, {}}, NameOf), "经由你的节点");
  EXPECT_EQ(ViaNodeText(ViaNode{ViaNode::Kind::Others, "acct:ann"}, NameOf), "经由 Ann 的节点");
  EXPECT_EQ(ViaNodeText(ViaNode{ViaNode::Kind::Unknown, {}}, NameOf), "经由节点");
  LocalizationService::Instance().SetPreferredLanguage("en");
}
