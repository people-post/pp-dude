// Help → Terms of Use and Privacy Policy (LegalTexts): Markdown files under assets/legal/, one per language with the
// plain file as the fallback; only those two names open.
#include "present/settings/LegalTexts.h"

#include <gtest/gtest.h>

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

LegalTexts WithFiles(std::map<std::string, std::string> files, std::vector<std::string>* asked = nullptr) {
  return LegalTexts([files = std::move(files), asked](const std::string& path, std::string& out) {
    if (asked != nullptr) {
      asked->push_back(path);
    }
    const auto found = files.find(path);
    if (found == files.end()) {
      return false;
    }
    out = found->second;
    return true;
  });
}

TEST(LegalTextsTest, TheLanguagesOwnFileComesFirstThenThePlainOne) {
  std::vector<std::string> asked;
  const LegalTexts texts = WithFiles(
      {{"legal/terms.md", "# Terms"}, {"legal/terms.zh-Hans.md", "# 条款"}, {"legal/privacy.md", "# P"}}, &asked);

  const std::optional<Document> chinese = texts.Open("terms", "zh-Hans", "使用条款");
  ASSERT_TRUE(chinese.has_value());
  EXPECT_EQ(chinese->title, "使用条款");
  EXPECT_EQ(chinese->format, DocumentFormat::Markdown);
  EXPECT_EQ(chinese->bytes, "# 条款");

  asked.clear();
  const std::optional<Document> privacy = texts.Open("privacy", "zh-Hans", "Privacy");
  ASSERT_TRUE(privacy.has_value());
  EXPECT_EQ(privacy->bytes, "# P");
  EXPECT_EQ(asked, (std::vector<std::string>{"legal/privacy.zh-Hans.md", "legal/privacy.md"}));
}

TEST(LegalTextsTest, OnlyTheTwoTextsOpenAndAMissingFileIsAnEmptyPage) {
  const LegalTexts texts = WithFiles({});
  EXPECT_FALSE(texts.Open("../secrets", "en", "x").has_value());
  EXPECT_FALSE(texts.Open("licences", "en", "x").has_value());
  const std::optional<Document> terms = texts.Open("terms", "en", "Terms of Use");
  ASSERT_TRUE(terms.has_value());
  EXPECT_TRUE(terms->bytes.empty());
}

TEST(LegalTextsTest, TheAppShipsBothTextsInEachLanguage) {
  for (const char* file : {"terms.md", "terms.zh-Hans.md", "privacy.md", "privacy.zh-Hans.md"}) {
    std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/legal/" + file, std::ios::binary);
    ASSERT_TRUE(in.good()) << file;
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str().rfind("# ", 0), 0u) << file << " starts with its heading";
  }
}

} // namespace
} // namespace pp::dude::present
