#include "view/contacts/ContactsChromeSync.h"

#include <gtest/gtest.h>
#include "view/types/Names.h"

TEST(ContactsChromeSyncTest, UnchangedIsNone) {
  const pp::dude::view::ContactsSurfaceSnapshot surface = {.detail_open = false, .contacts_unread = 0};
  const pp::dude::view::ContactsShellProjection layer = pp::dude::view::ProjectContactsShell(surface);
  EXPECT_EQ(pp::dude::view::ClassifyContactsChromeUpdate(layer, layer), pp::dude::view::ShellChromeOp::None);
}

TEST(ContactsChromeSyncTest, DetailOpenSyncsLayout) {
  const pp::dude::view::ContactsShellProjection synced =
      pp::dude::view::ProjectContactsShell({.detail_open = false, .contacts_unread = 0});
  const pp::dude::view::ContactsShellProjection next =
      pp::dude::view::ProjectContactsShell({.detail_open = true, .contacts_unread = 0});
  EXPECT_EQ(pp::dude::view::ClassifyContactsChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::SyncLayout);
}

TEST(ContactsChromeSyncTest, DetailCloseSyncsLayout) {
  const pp::dude::view::ContactsShellProjection synced =
      pp::dude::view::ProjectContactsShell({.detail_open = true, .contacts_unread = 2});
  const pp::dude::view::ContactsShellProjection next =
      pp::dude::view::ProjectContactsShell({.detail_open = false, .contacts_unread = 2});
  EXPECT_EQ(pp::dude::view::ClassifyContactsChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::SyncLayout);
}

TEST(ContactsChromeSyncTest, UnreadChangeDirtiesNav) {
  const pp::dude::view::ContactsShellProjection synced =
      pp::dude::view::ProjectContactsShell({.detail_open = true, .contacts_unread = 0});
  const pp::dude::view::ContactsShellProjection next =
      pp::dude::view::ProjectContactsShell({.detail_open = true, .contacts_unread = 3});
  EXPECT_EQ(pp::dude::view::ClassifyContactsChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::DirtyNav);
}

TEST(ContactsChromeSyncTest, DetailChangeWinsOverUnread) {
  const pp::dude::view::ContactsShellProjection synced =
      pp::dude::view::ProjectContactsShell({.detail_open = false, .contacts_unread = 0});
  const pp::dude::view::ContactsShellProjection next =
      pp::dude::view::ProjectContactsShell({.detail_open = true, .contacts_unread = 5});
  EXPECT_EQ(pp::dude::view::ClassifyContactsChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::SyncLayout);
}

TEST(ContactsChromeSyncTest, ProjectClampsNegativeUnread) {
  const pp::dude::view::ContactsShellProjection projection =
      pp::dude::view::ProjectContactsShell({.detail_open = false, .contacts_unread = -4});
  EXPECT_EQ(projection.contacts_unread, 0);
}
