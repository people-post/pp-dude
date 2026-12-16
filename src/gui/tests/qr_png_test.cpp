#include "present/QrPng.h"

#include "view/QrSvg.h"
#include "platform/ImageEncode.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <qrcodegen.hpp>

#include <string>

namespace pbr {
namespace {

TEST(QrPngTest, ThePngIsTheSameCodeWithWholePixelModulesAndAQuietZone) {
  const std::string text = "pp-browser-contact-v1:eyJhY2NvdW50X2lkIjoiYWNjb3VudDp4In0";
  auto png = QrPngBytes(text);
  ASSERT_TRUE(png) << png.error().message;
  SDL_Surface* image = DecodeImageUpright(png->data(), png->size(), "png");
  ASSERT_NE(image, nullptr);
  const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
  const int span = code.getSize() + 8;
  const int scale = kQrPngTargetPx / span;
  EXPECT_EQ(image->w, span * scale);
  EXPECT_EQ(image->h, span * scale);
  EXPECT_GT(image->w, 700) << "big enough to scan from a screen";
  int wrong = 0;
  for (int y = 0; y < image->h; ++y) {
    for (int x = 0; x < image->w; ++x) {
      Uint8 r = 0, g = 0, b = 0, a = 0;
      ASSERT_TRUE(SDL_ReadSurfacePixel(image, x, y, &r, &g, &b, &a));
      const bool dark = code.getModule(x / scale - 4, y / scale - 4);
      if (r != (dark ? 0 : 255) || g != r || b != r) {
        ++wrong;
      }
    }
  }
  EXPECT_EQ(wrong, 0) << "every pixel is black or white as the code says; the border is white";
  SDL_DestroySurface(image);
}

TEST(QrPngTest, TheSavedPictureKeepsMediumErrorCorrectionWhileTheScreenCodeIsLow) {
  const std::string text = "pp-browser-contact-v1:" + std::string(428, 'A');
  const auto low = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::LOW);
  const auto medium = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
  ASSERT_NE(low.getSize(), medium.getSize());
  QrShape screen;
  ASSERT_TRUE(QrSvgContent(text, &screen));
  EXPECT_EQ(screen.modules, low.getSize());
  auto png = QrPngBytes(text, 4000);
  ASSERT_TRUE(png);
  SDL_Surface* image = DecodeImageUpright(png->data(), png->size(), "png");
  ASSERT_NE(image, nullptr);
  EXPECT_EQ(image->w % (medium.getSize() + 8), 0) << "the picture is whole medium-code modules";
  EXPECT_NE(image->w % (low.getSize() + 8), 0);
  SDL_DestroySurface(image);
}

TEST(QrPngTest, APngOfTextNoQrCodeHoldsIsRefused) {
  EXPECT_FALSE(QrPngBytes(std::string(4000, 'x')));
}

} // namespace
} // namespace pbr
