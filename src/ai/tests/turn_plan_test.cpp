#include "ai/TurnPlan.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "ai/types/Names.h"

TEST(TurnPlanTest, ParsesAndValidatesKnownTools) {
  const std::string json = R"({
    "response_goal": "answer_question",
    "tools": [{ "name": "web_search", "arguments": { "query": "fed rates" } }],
    "render_mode": "blocks",
    "synthesis_hints": "Answer first."
  })";

  const auto doc = pp::dude::ai::TryParseObject(json);
  ASSERT_TRUE(doc.has_value());
  auto plan = pp::dude::ai::ParseTurnPlanJson(*doc, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(static_cast<bool>(plan));
  EXPECT_EQ(plan->response_goal, pp::dude::ai::ResponseGoal::AnswerQuestion);
  ASSERT_EQ(plan->tools.size(), 1u);
  EXPECT_EQ(plan->tools[0].name, "web_search");
  EXPECT_EQ(plan->render_mode, pp::dude::ai::RenderMode::Blocks);

  const std::vector<std::string> allowed = {"web_search", "blog_articles"};
  auto validated = pp::dude::ai::ValidateTurnPlan(*plan, allowed);
  EXPECT_TRUE(static_cast<bool>(validated));

  plan->tools.push_back({.name = "unknown_tool", .arguments = {}});
  auto rejected = pp::dude::ai::ValidateTurnPlan(*plan, allowed);
  EXPECT_FALSE(static_cast<bool>(rejected));
}

TEST(TurnPlanTest, ParsesFencedJsonOutput) {
  const std::string json = R"({
    "response_goal": "answer_question",
    "tools": [{ "name": "web_search", "arguments": { "query": "fed rates" } }],
    "render_mode": "blocks",
    "synthesis_hints": "Answer first."
  })";

  const std::string fenced = "Here is the plan:\n```json\n" + json + "\n```";
  auto from_llm = pp::dude::ai::ParseTurnPlanFromLlmOutput(fenced, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(static_cast<bool>(from_llm));
  ASSERT_EQ(from_llm->tools.size(), 1u);
}

TEST(TurnPlanTest, HandlesNullSynthesisHints) {
  const std::string null_hints = R"({
    "response_goal": "general",
    "tools": [{ "name": "list_conversations", "arguments": {} }],
    "render_mode": "blocks",
    "synthesis_hints": null
  })";

  auto doc = pp::dude::ai::TryParseObject(null_hints);
  ASSERT_TRUE(doc.has_value());
  auto plan = pp::dude::ai::ParseTurnPlanJson(*doc, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(static_cast<bool>(plan));
  ASSERT_EQ(plan->tools.size(), 1u);
  EXPECT_EQ(plan->tools[0].name, "list_conversations");
  EXPECT_TRUE(plan->synthesis_hints.empty());
}

TEST(TurnPlanTest, PeopleSearchShowsSelectableResultsEvenWhenPlannerOmitsListMode) {
  for (const std::string query : {"小明", "account:abc_DEF-123", "account:abc123"}) {
    pp::dude::ai::TurnPlan plan;
    plan.user_request = "帮我加 " + query + " 为好友";
    pp::dude::ai::Object arguments;
    arguments.set("query", query);
    plan.tools.push_back({.name = "search_people", .arguments = arguments});
    auto validated = pp::dude::ai::ValidateTurnPlan(plan, {"search_people", "list_contacts"});
    ASSERT_TRUE(validated);
    EXPECT_EQ(validated->render_mode, pp::dude::ai::RenderMode::PeopleList);
    EXPECT_EQ(validated->response_goal, pp::dude::ai::ResponseGoal::PeopleDiscovery);
    ASSERT_EQ(validated->tools.size(), 1u);
    EXPECT_EQ(validated->tools[0].arguments.getString("query"), query);
  }
}

TEST(TurnPlanTest, GeneralContactsOnlyPlanWithoutModeIsStillAList) {
  auto doc =
      pp::dude::ai::TryParseObject(R"({"response_goal":"general","tools":[{"name":"list_contacts","arguments":{}}]})");
  ASSERT_TRUE(doc.has_value());
  auto plan = pp::dude::ai::ParseTurnPlanJson(*doc, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(plan);
  EXPECT_FALSE(plan->render_mode_explicit);
  auto validated = pp::dude::ai::ValidateTurnPlan(*plan, {"list_contacts"});
  ASSERT_TRUE(validated);
  EXPECT_EQ(validated->render_mode, pp::dude::ai::RenderMode::PeopleList);
}

TEST(TurnPlanTest, GeneralContactsOnlyPlanWithExplicitBlocksStaysBlocks) {
  auto doc = pp::dude::ai::TryParseObject(R"({"response_goal":"general","render_mode":"blocks",
                                      "user_request":"How many contacts do I have?",
                                      "tools":[{"name":"list_contacts","arguments":{}}]})");
  ASSERT_TRUE(doc.has_value());
  auto plan = pp::dude::ai::ParseTurnPlanJson(*doc, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(plan);
  EXPECT_TRUE(plan->render_mode_explicit);
  auto validated = pp::dude::ai::ValidateTurnPlan(*plan, {"list_contacts"});
  ASSERT_TRUE(validated);
  EXPECT_EQ(validated->render_mode, pp::dude::ai::RenderMode::Blocks);
  EXPECT_EQ(validated->response_goal, pp::dude::ai::ResponseGoal::General);

  plan->response_goal = pp::dude::ai::ResponseGoal::PeopleDiscovery;
  validated = pp::dude::ai::ValidateTurnPlan(*plan, {"list_contacts"});
  ASSERT_TRUE(validated);
  EXPECT_EQ(validated->render_mode, pp::dude::ai::RenderMode::PeopleList);
}

TEST(TurnPlanTest, MixedDomainRequestsKeepTheirReplyMode) {
  pp::dude::ai::TurnPlan plan;
  plan.tools = {{.name = "search_people"}, {.name = "web_search"}};
  auto validated = pp::dude::ai::ValidateTurnPlan(plan, {"search_people", "web_search"});
  ASSERT_TRUE(validated);
  EXPECT_EQ(validated->render_mode, pp::dude::ai::RenderMode::Blocks);
}

TEST(TurnPlanTest, QuestionsAboutContactsKeepSynthesisForTheirAnswer) {
  for (const auto goal : {pp::dude::ai::ResponseGoal::AnswerQuestion, pp::dude::ai::ResponseGoal::Summarize}) {
    pp::dude::ai::TurnPlan plan;
    plan.response_goal = goal;
    plan.user_request = "Compare Alice and Bob's saved nicknames";
    plan.tools = {{.name = "list_contacts"}};
    auto validated = pp::dude::ai::ValidateTurnPlan(plan, {"list_contacts"});
    ASSERT_TRUE(validated);
    EXPECT_EQ(validated->render_mode, pp::dude::ai::RenderMode::Blocks);
    EXPECT_EQ(validated->response_goal, goal);
  }
}
