#include "view/ChatChromeSync.h"

#include <gtest/gtest.h>
#include "view/types/Names.h"

TEST(ChatChromeSyncTest, UnchangedIsNone) {
  const pp::dude::view::ChatShellProjection layer = pp::dude::view::ProjectChatShell({});
  EXPECT_EQ(pp::dude::view::ClassifyChatChromeUpdate(layer, layer), pp::dude::view::ShellChromeOp::None);
}

TEST(ChatChromeSyncTest, ActiveThreadSyncsLayout) {
  const pp::dude::view::ChatShellProjection synced = pp::dude::view::ProjectChatShell({.has_active_thread = false});
  const pp::dude::view::ChatShellProjection next = pp::dude::view::ProjectChatShell({.has_active_thread = true});
  EXPECT_EQ(pp::dude::view::ClassifyChatChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::SyncLayout);
}

TEST(ChatChromeSyncTest, SessionsUnreadDirtiesNav) {
  const pp::dude::view::ChatShellProjection synced =
      pp::dude::view::ProjectChatShell({.has_active_thread = true, .sessions_unread = 0});
  const pp::dude::view::ChatShellProjection next =
      pp::dude::view::ProjectChatShell({.has_active_thread = true, .sessions_unread = 2});
  EXPECT_EQ(pp::dude::view::ClassifyChatChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::DirtyNav);
}
