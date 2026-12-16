// Help → Open-source licences (SettingsLicences): the list holds the shipped components with their part, a row opens
// that component's text alone and Close goes back to the list; a build with no file shows the "missing" note.
#include "present/settings/SettingsLicences.h"

#include <gtest/gtest.h>

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr const char* kFile = R"(<!-- third-party-notices: pp-dude 1.2.0 -->
# pp-dude 1.2.0

## Shipped

### quirc

- **Version:** 1.2

#### `third_party/quirc/LICENSE`
```text
Permission to use, copy, modify, and/or distribute this software
for any purpose with or without fee is hereby granted.
```

### Inter

- **Version:** 4.001

## Build and test only

### Gradle wrapper

- **Version:** 8.12
)";

SettingsLicences WithText(const std::string& text, int* reads = nullptr) {
  return SettingsLicences([text, reads](std::string& out) {
    if (reads != nullptr) {
      ++*reads;
    }
    out = text;
    return true;
  });
}

TEST(SettingsLicencesTest, ListsTheShippedComponentsWithTheirPart) {
  int reads = 0;
  SettingsLicences licences = WithText(kFile, &reads);
  licences.Load();
  ASSERT_EQ(licences.RowsForTest().size(), 2u);
  EXPECT_EQ(std::string(licences.RowsForTest()[0].name), "quirc");
  EXPECT_EQ(std::string(licences.RowsForTest()[0].part), "pp-dude 1.2.0");
  EXPECT_EQ(std::string(licences.RowsForTest()[1].name), "Inter");
  EXPECT_FALSE(licences.MissingForTest());
  EXPECT_FALSE(licences.IsOpen());
  licences.Load();
  EXPECT_EQ(reads, 1) << "the file is read once";
}

TEST(SettingsLicencesTest, ARowOpensItsTextAndCloseGoesBack) {
  SettingsLicences licences = WithText(kFile);
  licences.Load();
  EXPECT_FALSE(licences.Open(2));
  EXPECT_FALSE(licences.Open(-1));
  EXPECT_FALSE(licences.IsOpen());

  ASSERT_TRUE(licences.Open(0));
  EXPECT_TRUE(licences.IsOpen());
  EXPECT_EQ(licences.OpenName(), "quirc");
  bool has_licence = false;
  for (const LicencesModel::Paragraph& paragraph : licences.ParagraphsForTest()) {
    has_licence = has_licence || std::string(paragraph.text).find("Permission to use") != std::string::npos;
    EXPECT_EQ(std::string(paragraph.text).find("Inter"), std::string::npos) << "one section at a time";
  }
  EXPECT_TRUE(has_licence);

  licences.Close();
  EXPECT_FALSE(licences.IsOpen());
  EXPECT_EQ(licences.OpenName(), "");
  EXPECT_TRUE(licences.ParagraphsForTest().empty());

  ASSERT_TRUE(licences.Open(1));
  licences.Load();
  EXPECT_FALSE(licences.IsOpen()) << "opening the page again shows the list";
}

TEST(SettingsLicencesTest, NoFileShowsTheMissingNote) {
  SettingsLicences licences([](std::string&) { return false; });
  licences.Load();
  EXPECT_TRUE(licences.MissingForTest());
  EXPECT_TRUE(licences.RowsForTest().empty());
  EXPECT_FALSE(licences.Open(0));
}

} // namespace
} // namespace pp::dude::present
