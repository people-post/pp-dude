// CJK radicals read as the ideographs they stand for (CjkRadicals): Unicode's EquivalentUnifiedIdeograph table, the
// regional forms where the CJK fonts draw a radical as another ideograph, and the language tags that choose them.
#include "present/document/CjkRadicals.h"

#include <gtest/gtest.h>

#include <string>

namespace pp::dude::present {
namespace {

TEST(CjkRadicalsTest, RadicalsAndStrokesBecomeTheirIdeographsAndNothingElseChanges) {
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F00), 0x4E00u) << "the first Kangxi radical: 一";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F64), 0x7528u) << "用";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2FD5), 0x9FA0u) << "the last Kangxi radical: 龠";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2EDA), 0x9875u) << "the simplified leaf radical: 页";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2E8C), 0x5C0Fu) << "inside a range of the table";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2E8D), 0x5C0Fu) << "its end";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2E87), 0x20628u) << "an ideograph past the BMP";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x31D2), 0x4E3Fu) << "a stroke: 丿";
  for (const uint32_t unchanged : {0x41u, 0x2E7Fu, 0x2E9Au, 0x2FDFu, 0x3000u, 0x7528u, 0x1F600u}) {
    EXPECT_EQ(EquivalentUnifiedIdeograph(unchanged), unchanged) << std::hex << unchanged;
  }
}

TEST(CjkRadicalsTest, TheDoorRadicalTakesTheRegionsForm) {
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F3E), 0x6236u) << "Unicode's table: 戶";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F3E, HanRegion::SimplifiedChinese), 0x6237u) << "户";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F3E, HanRegion::Japanese), 0x6238u) << "戸";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F3E, HanRegion::Korean), 0x6236u) << "戶";
  EXPECT_EQ(EquivalentUnifiedIdeograph(0x2F64, HanRegion::Japanese), 0x7528u) << "the rest as Unicode's";
}

TEST(CjkRadicalsTest, LanguageTagsChooseTheRegion) {
  EXPECT_EQ(HanRegionOfLanguage("zh-CN"), HanRegion::SimplifiedChinese);
  EXPECT_EQ(HanRegionOfLanguage("zh"), HanRegion::SimplifiedChinese);
  EXPECT_EQ(HanRegionOfLanguage("ZH-Hans-SG"), HanRegion::SimplifiedChinese);
  EXPECT_EQ(HanRegionOfLanguage("zh-TW"), HanRegion::Unicode);
  EXPECT_EQ(HanRegionOfLanguage("zh-Hant"), HanRegion::Unicode);
  EXPECT_EQ(HanRegionOfLanguage("zh-hk"), HanRegion::Unicode);
  EXPECT_EQ(HanRegionOfLanguage("ja-JP"), HanRegion::Japanese);
  EXPECT_EQ(HanRegionOfLanguage("ko"), HanRegion::Korean);
  for (const char* other : {"", "en-US", "zhx", "jav", "kok", "-", "zh-"}) {
    EXPECT_EQ(HanRegionOfLanguage(other),
              std::string(other).rfind("zh-", 0) == 0 ? HanRegion::SimplifiedChinese : HanRegion::Unicode)
        << other;
  }
}

TEST(CjkRadicalsTest, TextKeepsEverythingButTheRadicals) {
  EXPECT_EQ(WithUnifiedIdeographs("⽤⼾简介 ⼀ ok ⻚", HanRegion::SimplifiedChinese), "用户简介 一 ok 页");
  EXPECT_EQ(WithUnifiedIdeographs("“—…★", HanRegion::Unicode), "“—…★") << "E2 and E3 characters that are no radical";
  const std::string broken = std::string("a\xE2\xBD") + "\xE3" + "b\xE2";
  EXPECT_EQ(WithUnifiedIdeographs(broken, HanRegion::Unicode), broken) << "cut sequences are copied as they are";
  EXPECT_EQ(WithUnifiedIdeographs("", HanRegion::Unicode), "");
}

} // namespace
} // namespace pp::dude::present
