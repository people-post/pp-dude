#include "ai/TurnPlan.h"

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>
#include "ai/types/Names.h"

namespace {

std::string ReadFixture(const char* name) {
  std::ifstream in(std::string(PP_BROWSER_TURN_PLAN_FIXTURES_DIR) + "/" + name);
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

} // namespace

TEST(TurnPlannerTest, ParsesHeadlinesFixture) {
  const std::string fixture = ReadFixture("headlines.json");
  auto plan = pp::dude::ai::ParseTurnPlanFromLlmOutput(fixture, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(plan);
  EXPECT_EQ(plan->response_goal, pp::dude::ai::ResponseGoal::Headlines);
  ASSERT_FALSE(plan->tools.empty());
  EXPECT_EQ(plan->tools[0].name, "web_search");
}

TEST(TurnPlannerTest, ParsesPeopleDiscoveryFixture) {
  const std::string fixture = ReadFixture("people_discovery.json");
  auto plan = pp::dude::ai::ParseTurnPlanFromLlmOutput(fixture, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(plan);
  EXPECT_EQ(plan->render_mode, pp::dude::ai::RenderMode::PeopleList);
  ASSERT_FALSE(plan->tools.empty());
  EXPECT_EQ(plan->tools[0].name, "search_people");
}

TEST(TurnPlannerTest, ParsesChitchatWithNoTools) {
  const std::string fixture = ReadFixture("chitchat_no_tools.json");
  auto plan = pp::dude::ai::ParseTurnPlanFromLlmOutput(fixture, pp::dude::ai::TurnPlanSource::Planner);
  ASSERT_TRUE(plan);
  EXPECT_TRUE(plan->tools.empty());
  EXPECT_EQ(plan->response_goal, pp::dude::ai::ResponseGoal::General);
}
