#include "messaging/hub/ConversationsHub.h"
#include "messaging/hub/ConversationsFacade.h"
#include "product/MessagingTools.h"

#include "core/base/testing/TeardownLikeTheApp.h"

#include <gtest/gtest.h>
#include "product/types/Names.h"

TEST(MessagingToolsTest, FindingAFriendOffersSearchAndLeavesAdditionToTheSelectedRow) {
  pp::dude::product::SessionRuntimes runtimes; // the hub borrows them (never opened here)
  pp::core::test::TestOwner<pp::dude::product::ConversationsHub> hub{runtimes};
  pp::dude::product::ConversationsFacade facade(*hub);
  pp::dude::product::ToolRegistry registry;
  pp::dude::product::RegisterMessagingTools(registry, facade, runtimes.registrations);

  bool has_search = false;
  for (const auto& tool : registry.Tools()) {
    EXPECT_NE(tool.definition.name, "add_contact");
    if (tool.definition.name == "search_people") {
      has_search = true;
      EXPECT_EQ(tool.meta.risk, "read");
      EXPECT_FALSE(tool.meta.mutating);
    }
  }
  EXPECT_TRUE(has_search);
  // A stale model/tool call cannot bypass choosing a real result, even with a saved permission grant.
  EXPECT_FALSE(registry.Execute("add_contact", {}));
}
