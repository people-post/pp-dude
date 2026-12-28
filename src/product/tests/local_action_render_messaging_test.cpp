// The local "operate the app" renderer fed with what the REAL messaging tools return (registered on a real registry; no devices).
#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ConversationsHub.h"
#include "product/MessagingTools.h"
#include "i18n/LocalizationService.h"
#include "ai/LocalActionRender.h"
#include "messaging/ModelFacingJson.h"

#include "common/ValueJson.h"
#include "core/base/testing/TeardownLikeTheApp.h"

#include <gtest/gtest.h>
#include "product/types/Names.h"

TEST(LocalActionRenderMessagingTest, OpenAndStartConversationRenderTheContactName) {
  ASSERT_TRUE(pp::dude::product::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  pp::dude::product::LocalizationService::Instance().SetPreferredLanguage("en");

  pp::dude::product::SessionRuntimes runtimes; // the hub borrows them (never opened here)
  pp::core::test::TestOwner<pp::dude::product::ConversationsHub> hub{runtimes};
  pp::dude::product::ConversationsFacade facade(*hub);
  pp::dude::product::ToolRegistry registry;
  pp::dude::product::RegisterMessagingTools(registry, facade, runtimes.registrations);

  // Both tools return ThreadForModel(thread) on success.
  pp::dude::product::Thread thread;
  thread.id = "t1";
  const pp::dude::product::Object result = pp::dude::product::ThreadForModel(thread);
  pp::dude::product::LocalRenderContext ctx;
  ctx.name = "Old Wang";
  for (const char* tool : {"open_conversation", "start_conversation"}) {
    const std::string text = pp::dude::product::RenderLocalResult(tool, result, ctx);
    EXPECT_EQ(text, "Opened the chat with Old Wang.");
  }

  // Executing them needs a started hub (OpenThread on an idle hub crashes), so only their presence is checked.
  size_t found = 0;
  for (const auto& tool : registry.Tools()) {
    found += tool.definition.name == "open_conversation" || tool.definition.name == "start_conversation" ? 1 : 0;
  }
  EXPECT_EQ(found, 2u);

  // Readers that return arrays are people-list blocks elsewhere, not a card.
  EXPECT_TRUE(pp::dude::product::RenderLocalResult("list_contacts", pp::dude::product::Object{}, {}).empty());
}
