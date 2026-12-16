#include "ai/hub/TurnExecutor.h"
#include "ai/TurnPlan.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>
#include <string>
#include "ai/types/Names.h"

namespace {

void FillEchoRegistry(pp::dude::ai::ToolRegistry& registry) {
  pp::dude::ai::Object query_prop;
  query_prop.set("type", "string");
  pp::dude::ai::Object properties;
  properties.set("query", query_prop);
  pp::dude::ai::Object parameters;
  parameters.set("type", "object");
  parameters.set("properties", properties);

  registry.Register(pp::dude::ai::MakeTool(
      pp::dude::ai::ToolDefinition{"echo_tool", "echo", std::move(parameters)}, pp::dude::ai::ToolMeta{},
      [](const pp::dude::ai::Object& args) -> pp::dude::ai::Roe<std::string> { return pp::dude::ai::DumpJson(args); }));
}

} // namespace

TEST(TurnExecutorTest, ExecutesToolAndBuildsScratchMessages) {
  pp::dude::ai::TurnPlan plan;
  pp::dude::ai::Object args;
  args.set("query", "hello");
  plan.tools.push_back({.name = "echo_tool", .arguments = std::move(args)});

  pp::dude::ai::ToolRegistry registry;
  FillEchoRegistry(registry);
  const pp::dude::ai::TurnExecutionResult result = pp::dude::ai::TurnExecutor::Execute(plan, registry);
  EXPECT_TRUE(result.ok);
  ASSERT_EQ(result.tools_executed.size(), 1u);
  ASSERT_EQ(result.scratch_append.size(), 2u);
  EXPECT_EQ(result.scratch_append[0].role, "assistant");
  EXPECT_EQ(result.scratch_append[1].role, "tool");
  EXPECT_FALSE(result.people_list_blocks.has_value());
}

// The tools' contact JSON is model-facing and carries no remark; the people-list row still shows it (remark first,
// nickname in small print), taken from the local contacts on the device.
TEST(TurnExecutorTest, ContactRowsShowTheRemarkFromTheLocalContacts) {
  pp::dude::ai::ToolRegistry registry;
  registry.Register(pp::dude::ai::MakeTool(
      pp::dude::ai::ToolDefinition{"list_contacts", "contacts", pp::dude::ai::Object{}},
      pp::dude::ai::ToolMeta{.risk = "read"}, [](const pp::dude::ai::Object&) -> pp::dude::ai::Roe<std::string> {
        return std::string(R"([{"id":"c1","local":{"trust":"unknown"},"remote":{"nickname":"Wang"}}])");
      }));
  pp::dude::ai::TurnPlan plan;
  plan.render_mode = pp::dude::ai::RenderMode::PeopleList;
  plan.response_goal = pp::dude::ai::ResponseGoal::PeopleDiscovery;
  plan.tools.push_back({.name = "list_contacts", .arguments = pp::dude::ai::Object{}});

  pp::dude::ai::TurnExecutionOptions options;
  options.local_contacts = [] {
    return std::vector<pp::dude::ai::LocalPlanContact>{{.id = "c1", .remark = "欠钱的老王", .nickname = "Wang"}};
  };
  const pp::dude::ai::TurnExecutionResult result = pp::dude::ai::TurnExecutor::Execute(plan, registry, {}, options);
  ASSERT_TRUE(result.people_list_blocks.has_value());
  const std::string& blocks = *result.people_list_blocks;
  EXPECT_NE(blocks.find(R"("title":"欠钱的老王")"), std::string::npos) << blocks;
  EXPECT_NE(blocks.find("~Wang"), std::string::npos) << blocks;
  // The model-facing scratch (what a model would read) has no remark.
  for (const pp::dude::ai::ChatMessage& message : result.scratch_append) {
    EXPECT_EQ(message.content.find("欠钱的老王"), std::string::npos) << message.content;
  }

  // Without the port the row is the nickname, as before.
  const pp::dude::ai::TurnExecutionResult plain = pp::dude::ai::TurnExecutor::Execute(plan, registry);
  ASSERT_TRUE(plain.people_list_blocks.has_value());
  EXPECT_EQ(plain.people_list_blocks->find("欠钱的老王"), std::string::npos);
}
