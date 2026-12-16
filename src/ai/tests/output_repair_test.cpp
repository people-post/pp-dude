#include "ai/PromptBuilder.h"
#include "ai/TurnPlan.h"

#include <gtest/gtest.h>

#include <string>
#include "ai/types/Names.h"

TEST(OutputRepairTest, BuildsSynthesisAndRepairPrompts) {
  pp::dude::ai::TurnPlan plan;
  plan.user_request = "Why is the Fed raising rates?";
  plan.response_goal = pp::dude::ai::ResponseGoal::AnswerQuestion;
  plan.synthesis_hints = "Answer directly.";

  const std::string synthesis = pp::dude::ai::PromptBuilder::BuildSynthesisPrompt(plan);
  EXPECT_NE(synthesis.find("answer_question"), std::string::npos);
  EXPECT_NE(synthesis.find("Why is the Fed raising rates?"), std::string::npos);
  EXPECT_NE(synthesis.find("Answer directly."), std::string::npos);

  const std::string repair =
      pp::dude::ai::PromptBuilder::BuildOutputRepairPrompt(plan, "bad json", "missing blocks array");
  EXPECT_NE(repair.find("missing blocks array"), std::string::npos);
  EXPECT_NE(repair.find("bad json"), std::string::npos);
}

TEST(OutputRepairTest, PlannerPromptAndSystemPromptAreConstrained) {
  const std::string catalog = "- web_search [knowledge, read]: Search the web\n";
  const std::string planner = pp::dude::ai::PromptBuilder::BuildPlannerPrompt(catalog);
  EXPECT_NE(planner.find("response_goal"), std::string::npos);
  EXPECT_NE(planner.find("people_list"), std::string::npos);
  EXPECT_NE(planner.find("AVAILABLE TOOLS"), std::string::npos);
  EXPECT_NE(planner.find("web_search [knowledge, read]"), std::string::npos);
  EXPECT_NE(planner.find("Never invent tool names"), std::string::npos);

  const std::string system_prompt = pp::dude::ai::PromptBuilder::BuildChatAgentSystemPrompt("- web_search: test\n");
  EXPECT_NE(system_prompt.find("REFINEMENT TOOL USE"), std::string::npos);
  EXPECT_EQ(system_prompt.find("MUST call web_search"), std::string::npos);
}
