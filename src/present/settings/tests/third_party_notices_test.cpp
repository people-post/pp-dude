// The licences file's index (ThirdPartyNotices): the shipped components of each joined part, and one section read as
// the Markdown its document page shows. The file this repository ships is read too: every component it lists must come
// out of the index, with something to show.
#include "present/settings/ThirdPartyNotices.h"

#include "present/document/DocumentBlocks.h"
#include "present/document/tests/DocumentBlockPrint.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr const char* kJoined = R"(<!-- third-party-notices: pp-dude 1.1.0 -->
# pp-dude 1.1.0

# Third-party notices: pp-dude

Free text, with a ### line in it that is not a heading.

## Shipped

### quirc

- **Version:** 1.2
- **Licence:** `ISC`

#### `third_party/quirc/LICENSE`
```text
quirc -- QR-code recognition library

### not a heading inside a fence
```

### Inter

- **Version:** 4.001

## Build and test only

### Gradle wrapper

- **Version:** 8.12

<!-- third-party-notices: pp-cpp-ui v0.9.3 -->
# pp-cpp-ui v0.9.3

# Third-party notices: pp-cpp-ui

## Shipped

### FreeType

- **Version:** 2.13.3
)";

std::string Section(const std::string& text, const ThirdPartyNotice& notice) {
  return text.substr(notice.begin, notice.end - notice.begin);
}

TEST(ThirdPartyNoticesTest, IndexListsShippedComponentsByPart) {
  const std::string text = kJoined;
  const std::vector<ThirdPartyNotice> notices = IndexThirdPartyNotices(text);
  ASSERT_EQ(notices.size(), 3u);
  EXPECT_EQ(notices[0].part, "pp-dude 1.1.0");
  EXPECT_EQ(notices[0].name, "quirc");
  EXPECT_EQ(notices[1].name, "Inter");
  EXPECT_EQ(notices[2].part, "pp-cpp-ui v0.9.3");
  EXPECT_EQ(notices[2].name, "FreeType");
  // A section ends at the next heading; the fenced "###" line stays inside quirc's.
  EXPECT_NE(Section(text, notices[0]).find("not a heading inside a fence"), std::string::npos);
  EXPECT_EQ(Section(text, notices[0]).find("### Inter"), std::string::npos);
  EXPECT_EQ(Section(text, notices[1]).find("Gradle"), std::string::npos);
  EXPECT_NE(Section(text, notices[2]).find("2.13.3"), std::string::npos);
}

TEST(ThirdPartyNoticesTest, ASectionReadsAsMarkdownWithItsLicenceTextKept) {
  const std::string text = kJoined;
  const std::vector<ThirdPartyNotice> notices = IndexThirdPartyNotices(text);
  ASSERT_FALSE(notices.empty());
  using Kind = DocumentBlock::Kind;
  const std::vector<DocumentBlock> expected = {
      {Kind::Item, 0, "\xE2\x80\xA2", "Version: 1.2", {{0, kDocumentBold}, {8, 0}}},
      {Kind::Item, 0, "\xE2\x80\xA2", "Licence: ISC", {{0, kDocumentBold}, {8, 0}, {9, kDocumentCode}}},
      {Kind::Heading, 3, "", "third_party/quirc/LICENSE", {{0, kDocumentCode}}},
      {Kind::Code, 0, "", "quirc -- QR-code recognition library\n\n### not a heading inside a fence"},
  };
  EXPECT_EQ(MarkdownBlocks(Section(text, notices[0])), expected);
}

TEST(ThirdPartyNoticesTest, NoMarkerOrNoShippedPartListsNothingWrong) {
  EXPECT_TRUE(IndexThirdPartyNotices("").empty());
  EXPECT_TRUE(IndexThirdPartyNotices("# Notices\n\nThis repository carries no third-party code.\n").empty());
  const std::vector<ThirdPartyNotice> plain = IndexThirdPartyNotices("## Shipped\n\n### zlib\n\ntext\n");
  ASSERT_EQ(plain.size(), 1u);
  EXPECT_EQ(plain[0].part, "");
  EXPECT_EQ(plain[0].name, "zlib");
}

TEST(ThirdPartyNoticesTest, ThisRepositorysFileIndexesEveryShippedSection) {
  std::ifstream in(std::string(PP_SOURCE_DIR) + "/THIRD_PARTY_NOTICES.md", std::ios::binary);
  ASSERT_TRUE(in) << "THIRD_PARTY_NOTICES.md at the repository's root";
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const std::vector<ThirdPartyNotice> notices = IndexThirdPartyNotices(text);
  std::vector<std::string> names;
  for (const ThirdPartyNotice& notice : notices) {
    names.push_back(notice.name);
    EXPECT_FALSE(MarkdownBlocks(Section(text, notice)).empty()) << notice.name;
  }
  EXPECT_NE(std::find(names.begin(), names.end(), "quirc"), names.end());
  EXPECT_NE(std::find(names.begin(), names.end(), "Noto Sans CJK"), names.end());
  EXPECT_EQ(std::find(names.begin(), names.end(), "Gradle wrapper"), names.end()) << "build-only: not in the app";
}

} // namespace
} // namespace pp::dude::present
