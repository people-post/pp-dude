#include "view/QrSvg.h"

#include <gtest/gtest.h>
#include <qrcodegen.hpp>

#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

TEST(QrSvgTest, AnInviteBecomesDarkModulesOnWhite) {
  auto svg = QrSvgContent("pp-browser-contact-v1:eyJhY2NvdW50X2lkIjoiYWNjb3VudDp4In0");
  ASSERT_TRUE(svg) << svg.error().message;
  EXPECT_NE(svg->find("fill=\"#ffffff\""), std::string::npos);
  EXPECT_NE(svg->find("<path fill=\"#000000\""), std::string::npos);
  EXPECT_NE(svg->find("h1v1h-1z"), std::string::npos);
}

TEST(QrSvgTest, LowErrorCorrectionMakesASmallerCodeForTheSameContactPayload) {
  const std::string text = "pp-browser-contact-v1:" + std::string(428, 'A'); // about the size of a real contact code
  ASSERT_EQ(text.size(), 450u);
  QrShape got;
  auto svg = QrSvgContent(text, &got);
  ASSERT_TRUE(svg) << svg.error().message;
  const auto* shape = &got;
  const auto low = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::LOW);
  const auto medium = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
  EXPECT_EQ(shape->version, low.getVersion());
  EXPECT_EQ(shape->modules, low.getSize());
  EXPECT_EQ(shape->bytes, 450);
  EXPECT_LT(shape->version, medium.getVersion());
  EXPECT_LT(shape->modules, medium.getSize());
  // The SVG draws exactly that code: the dark modules of the L code, nothing else.
  int dark = 0;
  for (int y = 0; y < low.getSize(); ++y) {
    for (int x = 0; x < low.getSize(); ++x) {
      dark += low.getModule(x, y) ? 1 : 0;
    }
  }
  int drawn = 0;
  for (size_t at = svg->find("h1v1h-1z"); at != std::string::npos; at = svg->find("h1v1h-1z", at + 1)) {
    ++drawn;
  }
  EXPECT_EQ(drawn, dark);
}

TEST(QrSvgTest, AQrCodeOnAPhoneIsAsWideAsThePageAllowsWithTwentyDpEachSideAtMost340) {
  EXPECT_EQ(QrPhoneDisplayDp(360.f, 2000.f), 320);
  EXPECT_EQ(QrPhoneDisplayDp(393.f, 2000.f), 340);
  EXPECT_EQ(QrPhoneDisplayDp(375.f, 2000.f), 335);
  EXPECT_EQ(QrPhoneDisplayDp(320.f, 2000.f), 280);
  EXPECT_EQ(QrPhoneDisplayDp(430.f, 2000.f), 340);
  EXPECT_EQ(QrPhoneDisplayDp(10.f, 2000.f), 1);
}

TEST(QrSvgTest, AShortPageShrinksTheCodeToLeaveRoomForTheNameAndButtonsButNeverBelow200) {
  EXPECT_EQ(QrPhoneDisplayDp(393.f, 852.f), 340); // a tall phone is not limited by its height
  EXPECT_EQ(QrPhoneDisplayDp(375.f, 667.f), 267); // a small phone
  EXPECT_EQ(QrPhoneDisplayDp(852.f, 393.f), 200); // phone landscape: the floor; the page scrolls
  EXPECT_EQ(QrPhoneDisplayDp(160.f, 393.f), 120); // a page narrower than the floor keeps its margins
}

TEST(QrSvgTest, ALinkCodeOnAPhoneIsThePagesWidthLess24dpWithNoCapAndTheHeightRuleOnAShortPage) {
  EXPECT_EQ(QrPhoneLinkDisplayDp(390.f, 844.f), 366) << "the whole picture, quiet zone included";
  EXPECT_EQ(QrPhoneLinkDisplayDp(430.f, 932.f), 406) << "no 340dp cap";
  EXPECT_EQ(QrPhoneLinkDisplayDp(360.f, 640.f), 240) << "the height rule leaves 640 - 400";
  EXPECT_EQ(QrPhoneLinkDisplayDp(320.f, 568.f), 200) << "568 - 400 = 168 is under the 200dp floor; the width gives 296";
  EXPECT_EQ(QrPhoneLinkDisplayDp(320.f, 2000.f), 296);
  EXPECT_EQ(QrPhoneLinkDisplayDp(10.f, 2000.f), 1);
}

TEST(QrSvgTest, TheQuietZoneStaysFourModulesAndTheCodeIsBlackOnWhiteWhateverTheTheme) {
  auto svg = QrSvgContent("hello");
  ASSERT_TRUE(svg);
  EXPECT_NE(svg->find("<rect width=\"100\" height=\"100\" fill=\"#ffffff\"/>"), std::string::npos);
  EXPECT_NE(svg->find("M4 4h1v1h-1z"), std::string::npos); // the top-left finder corner sits 4 modules in
}

TEST(QrSvgTest, TextNoQrCodeHoldsIsRefused) {
  EXPECT_FALSE(QrSvgContent(std::string(4000, 'x')));
}

} // namespace
} // namespace pp::dude::view
