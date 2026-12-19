// Help → Open-source licences (SettingsLicences): the list holds the shipped components with their part, a row gives
// that component's section alone as a Markdown document titled with its name (opened on a document page of its own);
// a build with no file shows the "missing" note.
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
  licences.Load();
  EXPECT_EQ(reads, 1) << "the file is read once";
}

TEST(SettingsLicencesTest, ARowGivesItsSectionAsAMarkdownDocument) {
  SettingsLicences licences = WithText(kFile);
  licences.Load();
  EXPECT_FALSE(licences.Open(2));
  EXPECT_FALSE(licences.Open(-1));

  const std::optional<Document> quirc = licences.Open(0);
  ASSERT_TRUE(quirc);
  EXPECT_EQ(quirc->title, "quirc");
  EXPECT_EQ(quirc->format, DocumentFormat::Markdown);
  EXPECT_NE(quirc->bytes.find("Permission to use"), std::string::npos);
  EXPECT_NE(quirc->bytes.find("#### `third_party/quirc/LICENSE`"), std::string::npos) << "as the file has it";
  EXPECT_EQ(quirc->bytes.find("Inter"), std::string::npos) << "one section at a time";
  EXPECT_EQ(quirc->bytes.find("### quirc"), std::string::npos) << "the name is the page's title";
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
