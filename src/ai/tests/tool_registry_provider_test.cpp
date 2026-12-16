#include "ai/IToolProvider.h"
#include "ai/ToolRegistry.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "ai/types/Names.h"

namespace {

pp::dude::ai::Object EmptyObjectSchema() {
  pp::dude::ai::Object schema;
  schema.set("type", "object");
  schema.set("properties", pp::dude::ai::Object{});
  return schema;
}

class FakeToolProvider : public pp::dude::ai::IToolProvider {
public:
  std::string Id() const override { return "fake"; }

  std::vector<pp::dude::ai::ToolDescriptor> ListTools() override {
    pp::dude::ai::ToolDescriptor tool;
    tool.definition.name = "echo_tool";
    tool.definition.description = "Echoes arguments";
    tool.definition.parameters = EmptyObjectSchema();
    tool.meta.domain = "general";
    tool.meta.risk = "read";
    tool.execute = [](const pp::dude::ai::Object& arguments) -> pp::dude::ai::Roe<std::string> {
      return pp::dude::ai::DumpJson(arguments);
    };
    return {std::move(tool)};
  }
};

} // namespace

TEST(ToolRegistryProviderTest, RegisterProviderFillsProviderMetaAndSummary) {
  pp::dude::ai::ToolRegistry registry;
  FakeToolProvider provider;
  registry.RegisterProvider(provider);

  ASSERT_EQ(registry.Tools().size(), 1u);
  EXPECT_EQ(registry.Tools()[0].meta.provider, "fake");
  EXPECT_EQ(registry.Tools()[0].meta.domain, "general");

  const std::string summary = registry.SummaryForPrompt();
  EXPECT_NE(summary.find("echo_tool [general, read]"), std::string::npos);
  EXPECT_NE(summary.find("Echoes arguments"), std::string::npos);

  pp::dude::ai::Object args;
  args.set("ok", true);
  auto result = registry.Execute("echo_tool", args);
  ASSERT_TRUE(result);
  EXPECT_NE(result->find("\"ok\":true"), std::string::npos);
}

TEST(ToolRegistryProviderTest, RegisterProviderSkipsDuplicateNames) {
  pp::dude::ai::ToolRegistry registry;
  pp::dude::ai::ToolDescriptor first;
  first.definition.name = "echo_tool";
  first.definition.description = "first";
  first.definition.parameters = pp::dude::ai::Object{};
  first.execute = [](const pp::dude::ai::Object&) -> pp::dude::ai::Roe<std::string> { return std::string("first"); };
  registry.Register(std::move(first));

  FakeToolProvider provider;
  registry.RegisterProvider(provider);
  ASSERT_EQ(registry.Tools().size(), 1u);
  EXPECT_EQ(registry.Tools()[0].definition.description, "first");
}
