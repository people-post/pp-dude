#include "i18n/ScriptLanguageDetector.h"

#include <gtest/gtest.h>
#include "i18n/types/Names.h"

TEST(ScriptLanguageDetectorTest, DetectsJapanese) {
  EXPECT_EQ(pp::dude::i18n::DetectChatMessageLanguage("こんにちは"), "ja");
}

TEST(ScriptLanguageDetectorTest, DetectsKorean) {
  EXPECT_EQ(pp::dude::i18n::DetectChatMessageLanguage("안녕하세요"), "ko");
}

TEST(ScriptLanguageDetectorTest, DetectsTraditionalChinese) {
  EXPECT_EQ(pp::dude::i18n::DetectChatMessageLanguage("臺灣"), "zh-Hant");
}

TEST(ScriptLanguageDetectorTest, DetectsSimplifiedChinese) {
  EXPECT_EQ(pp::dude::i18n::DetectChatMessageLanguage("你好"), "zh-Hans");
}

TEST(ScriptLanguageDetectorTest, LatinOnlyHasNoLanguage) {
  EXPECT_FALSE(pp::dude::i18n::DetectChatMessageLanguage("Hello world").has_value());
}

TEST(ScriptLanguageDetectorTest, ApplyLangAttributeInsertsTag) {
  const std::string tag = pp::dude::i18n::ApplyLangAttribute(R"(<div class="bubble")", "你好");
  EXPECT_NE(tag.find(R"(lang="zh-Hans")"), std::string::npos);
}
