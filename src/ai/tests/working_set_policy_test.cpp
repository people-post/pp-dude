#include "ai/WorkingSetPolicy.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>

#include <string>
#include "ai/types/Names.h"

TEST(WorkingSetPolicyTest, RoutesFeedAndAnswerTurns) {
  const auto feed_routing =
      pp::dude::ai::RouteTurn(pp::dude::ai::ResponseGoal::DisplayFeed, pp::dude::ai::RenderMode::Blocks);
  EXPECT_TRUE(feed_routing.panel_primary);
  EXPECT_TRUE(feed_routing.auto_open_eligible);

  const auto answer_routing =
      pp::dude::ai::RouteTurn(pp::dude::ai::ResponseGoal::AnswerQuestion, pp::dude::ai::RenderMode::Blocks);
  EXPECT_FALSE(answer_routing.panel_primary);
  EXPECT_TRUE(answer_routing.auto_open_eligible);
}

TEST(WorkingSetPolicyTest, EvaluatesBlockEligibilityByShape) {
  const auto long_list_doc = pp::dude::ai::TryParseObject(R"({
    "type": "long_list",
    "items": [{ "title": "Alice" }]
  })");
  ASSERT_TRUE(long_list_doc.has_value());
  const auto long_list_eligibility =
      pp::dude::ai::EvaluateBlock(*long_list_doc, pp::dude::ai::ResponseGoal::PeopleDiscovery);
  EXPECT_TRUE(long_list_eligibility.eligible);
  EXPECT_EQ(long_list_eligibility.kind, pp::dude::ai::WorkingSetKind::LongList);
  EXPECT_EQ(long_list_eligibility.affinity, pp::dude::ai::WorkingSetAffinity::Feed);

  const auto small_table_doc = pp::dude::ai::TryParseObject(R"({
    "type": "table",
    "headers": ["A", "B"],
    "rows": [["1", "2"], ["3", "4"]]
  })");
  ASSERT_TRUE(small_table_doc.has_value());
  const auto small_table_eligibility =
      pp::dude::ai::EvaluateBlock(*small_table_doc, pp::dude::ai::ResponseGoal::General);
  EXPECT_FALSE(small_table_eligibility.eligible);

  const auto large_table_doc = pp::dude::ai::TryParseObject(R"({
    "type": "table",
    "headers": ["A", "B", "C", "D"],
    "rows": [["1","2","3","4"],["5","6","7","8"],["9","10","11","12"],["13","14","15","16"],["17","18","19","20"]]
  })");
  ASSERT_TRUE(large_table_doc.has_value());
  const auto large_table_eligibility =
      pp::dude::ai::EvaluateBlock(*large_table_doc, pp::dude::ai::ResponseGoal::General);
  EXPECT_TRUE(large_table_eligibility.eligible);
  EXPECT_EQ(large_table_eligibility.kind, pp::dude::ai::WorkingSetKind::Table);
}

TEST(WorkingSetPolicyTest, InfersPeopleDiscoveryFromBlocks) {
  const std::string feed_json = R"({"blocks":[{"type":"long_list","items":[{"title":"A"}]}]})";
  EXPECT_EQ(pp::dude::ai::InferResponseGoalFromBlocksJson(feed_json), pp::dude::ai::ResponseGoal::PeopleDiscovery);
}
