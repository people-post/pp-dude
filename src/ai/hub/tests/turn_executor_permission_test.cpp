#include "ai/ToolPermissionPolicy.h"
#include "ai/hub/TurnExecutor.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>

#include <string>
#include <unordered_set>
#include "ai/types/Names.h"

namespace {

pp::dude::ai::Object EmptyObjectSchema() {
  pp::dude::ai::Object schema;
  schema.set("type", "object");
  schema.set("properties", pp::dude::ai::Object{});
  return schema;
}

} // namespace

TEST(TurnExecutorPermissionTest, StopsBeforeMutatingAskTool) {
  pp::dude::ai::ToolRegistry registry;
  registry.Register(pp::dude::ai::MakeTool(
      pp::dude::ai::ToolDefinition{"list_contacts", "list", EmptyObjectSchema()},
      pp::dude::ai::ToolMeta{.domain = "people", .risk = "read", .mutating = false},
      [](const pp::dude::ai::Object&) -> pp::dude::ai::Roe<std::string> { return std::string("[]"); }));
  registry.Register(
      pp::dude::ai::MakeTool(pp::dude::ai::ToolDefinition{"add_contact", "add", EmptyObjectSchema()},
                             pp::dude::ai::ToolMeta{.domain = "people", .risk = "write", .mutating = true},
                             [](const pp::dude::ai::Object&) -> pp::dude::ai::Roe<std::string> {
                               ADD_FAILURE() << "mutating tool should not execute before permission";
                               return std::string("{}");
                             }));

  pp::dude::ai::TurnPlan plan;
  plan.tools.push_back({.name = "list_contacts", .arguments = {}});
  plan.tools.push_back({.name = "add_contact", .arguments = {}});

  pp::dude::ai::TurnExecutionOptions options;
  const pp::dude::ai::TurnExecutionResult result = pp::dude::ai::TurnExecutor::Execute(plan, registry, {}, options);
  EXPECT_TRUE(result.ok);
  EXPECT_TRUE(result.needs_permission);
  ASSERT_EQ(result.tools_executed.size(), 1u);
  EXPECT_EQ(result.tools_executed[0], "list_contacts");
  ASSERT_EQ(result.offered_tools.size(), 1u);
  EXPECT_EQ(result.offered_tools[0].name, "add_contact");
  EXPECT_EQ(result.next_tool_index, 1u);
}

// PB-015: the prompt names what will run with what, and "Always" is not offered for every write tool.
