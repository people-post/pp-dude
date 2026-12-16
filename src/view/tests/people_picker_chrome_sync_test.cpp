#include "view/contacts/PeoplePickerChromeSync.h"

#include <gtest/gtest.h>
#include "view/types/Names.h"

TEST(PeoplePickerChromeSyncTest, UnchangedIsNone) {
  const pp::dude::view::PeoplePickerShellProjection layer = pp::dude::view::ProjectPeoplePickerShell({});
  EXPECT_EQ(pp::dude::view::ClassifyPeoplePickerChromeUpdate(layer, layer), pp::dude::view::ShellChromeOp::None);
}

TEST(PeoplePickerChromeSyncTest, OverlayOpenSyncsLayout) {
  const pp::dude::view::PeoplePickerShellProjection synced =
      pp::dude::view::ProjectPeoplePickerShell({.overlay_open = false});
  const pp::dude::view::PeoplePickerShellProjection next =
      pp::dude::view::ProjectPeoplePickerShell({.overlay_open = true});
  EXPECT_EQ(pp::dude::view::ClassifyPeoplePickerChromeUpdate(synced, next), pp::dude::view::ShellChromeOp::SyncLayout);
}
