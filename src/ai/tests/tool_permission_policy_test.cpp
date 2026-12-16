#include "ai/ToolPermissionPolicy.h"
#include "ai/ToolPermissionPrompt.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>

#include <string>
#include <unordered_set>
#include "ai/types/Names.h"

TEST(ToolPermissionPolicyTest, DefaultsAskForWriteAllowForRead) {
  pp::dude::ai::ToolPermissionsPrefs prefs;
  pp::dude::ai::ToolMeta read_meta{.domain = "knowledge", .risk = "read", .mutating = false};
  pp::dude::ai::ToolMeta write_meta{.domain = "people", .risk = "write", .mutating = true};

  EXPECT_EQ(pp::dude::ai::ToolPermissionPolicy::Evaluate("web_search", read_meta, prefs).verdict,
            pp::dude::ai::ToolPermissionVerdict::Allow);
  EXPECT_EQ(pp::dude::ai::ToolPermissionPolicy::Evaluate("add_contact", write_meta, prefs).verdict,
            pp::dude::ai::ToolPermissionVerdict::Ask);
}

TEST(ToolPermissionPolicyTest, ByToolAndSessionGrant) {
  pp::dude::ai::ToolPermissionsPrefs prefs;
  pp::dude::ai::ToolMeta write_meta{.risk = "write", .mutating = true};
  pp::dude::ai::ToolPermissionPolicy::SetToolDecision(prefs, "add_contact", "allow");
  EXPECT_EQ(pp::dude::ai::ToolPermissionPolicy::Evaluate("add_contact", write_meta, prefs).verdict,
            pp::dude::ai::ToolPermissionVerdict::Allow);

  pp::dude::ai::ToolPermissionPolicy::SetToolDecision(prefs, "add_contact", "deny");
  EXPECT_EQ(pp::dude::ai::ToolPermissionPolicy::Evaluate("add_contact", write_meta, prefs).verdict,
            pp::dude::ai::ToolPermissionVerdict::Deny);

  std::unordered_set<std::string> grants{"add_contact"};
  EXPECT_EQ(pp::dude::ai::ToolPermissionPolicy::Evaluate("add_contact", write_meta, prefs, grants).verdict,
            pp::dude::ai::ToolPermissionVerdict::Allow);
}

TEST(ToolPermissionPromptTest, BuildsChoiceWithApprovalId) {
  const std::string blocks =
      pp::dude::ai::BuildToolPermissionChoiceBlocks("apr-1", {{.name = "add_contact", .arguments = {}}}, true);
  EXPECT_NE(blocks.find("tool_permission"), std::string::npos);
  EXPECT_NE(blocks.find("apr-1"), std::string::npos);
  EXPECT_NE(blocks.find("allow_once"), std::string::npos);
  EXPECT_NE(blocks.find("allow_always"), std::string::npos);
  EXPECT_NE(blocks.find("deny"), std::string::npos);
}

TEST(ToolPermissionPolicyTest, AllowAlwaysIsOnlyForOrdinaryWriteTools) {
  EXPECT_TRUE(
      pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible({.domain = "people", .risk = "write", .mutating = true}));
  EXPECT_TRUE(pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible(
      {.domain = "settings", .risk = "write", .mutating = true}));
  // Security and identity settings, and anything destructive, are confirmed every time.
  EXPECT_FALSE(pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible(
      {.domain = "security", .risk = "write", .mutating = true}));
  EXPECT_FALSE(pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible(
      {.domain = "identity", .risk = "write", .mutating = true}));
  EXPECT_FALSE(pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible(
      {.domain = "people", .risk = "destructive", .mutating = true}));
  EXPECT_FALSE(
      pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible({.domain = "people", .risk = "read", .mutating = false}));
  // An unknown tool (no descriptor) has an empty meta: never remembered.
  EXPECT_FALSE(pp::dude::ai::ToolPermissionPolicy::AllowAlwaysEligible({}));
}

TEST(ToolPermissionPromptTest, AlwaysOptionIsOfferedOnlyWhenAllowed) {
  const std::vector<pp::dude::ai::PlannedToolCall> tools = {{.name = "add_contact", .arguments = {}}};
  const std::string with = pp::dude::ai::BuildToolPermissionChoiceBlocks("apr-1", tools, /*offer_allow_always=*/true);
  EXPECT_NE(with.find("allow_always"), std::string::npos);
  const std::string without =
      pp::dude::ai::BuildToolPermissionChoiceBlocks("apr-1", tools, /*offer_allow_always=*/false);
  EXPECT_EQ(without.find("allow_always"), std::string::npos);
  EXPECT_NE(without.find("allow_once"), std::string::npos);
  EXPECT_NE(without.find("\"deny\""), std::string::npos);
}
