// A received picture shown in the app's viewer (projects/in-app-reader ir3) is decoded from its bytes in memory:
// the right way up, scaled to the viewer's long side, premultiplied for a texture made from memory, and one with more
// pixels than allowed is refused from its header before it is decoded.
#include "platform/PictureDecode.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace pp::dude::platform {
namespace {

// A `width` x `height` PNG, left half opaque red and right half half-transparent white.
std::vector<uint8_t> TwoTonePng(const int width, const int height) {
  SDL_Surface* s = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
  SDL_Rect left{0, 0, width / 2, height};
  SDL_Rect right{width / 2, 0, width - width / 2, height};
  SDL_FillSurfaceRect(s, &left, SDL_MapSurfaceRGBA(s, 255, 0, 0, 255));
  SDL_FillSurfaceRect(s, &right, SDL_MapSurfaceRGBA(s, 255, 255, 255, 128));
  SDL_IOStream* io = SDL_IOFromDynamicMem();
  EXPECT_TRUE(IMG_SavePNG_IO(s, io, false)) << SDL_GetError();
  SDL_DestroySurface(s);
  std::vector<uint8_t> png(static_cast<size_t>(SDL_GetIOSize(io)));
  SDL_SeekIO(io, 0, SDL_IO_SEEK_SET);
  SDL_ReadIO(io, png.data(), png.size());
  SDL_CloseIO(io);
  return png;
}

const uint8_t* PixelAt(const DecodedPicture& picture, const int x, const int y) {
  return picture.rgba.data() + (static_cast<size_t>(y) * picture.width + x) * 4;
}

TEST(PictureDecodeTest, APictureIsScaledToTheLongSideAndPremultiplied) {
  const std::vector<uint8_t> png = TwoTonePng(400, 100);
  const PictureDecodeResult result = DecodePictureBytes(png.data(), png.size(), "png", 200, 1'000'000, true);
  ASSERT_TRUE(result.picture) << result.detail;
  EXPECT_EQ(result.failure, PictureDecodeFailure::None);
  const DecodedPicture& picture = *result.picture;
  EXPECT_EQ(picture.full_width, 400);
  EXPECT_EQ(picture.full_height, 100);
  EXPECT_EQ(picture.width, 200);
  EXPECT_EQ(picture.height, 50);
  ASSERT_EQ(picture.rgba.size(), static_cast<size_t>(200 * 50 * 4));
  const uint8_t* red = PixelAt(picture, 20, 25);
  EXPECT_EQ(red[0], 255);
  EXPECT_EQ(red[1], 0);
  EXPECT_EQ(red[3], 255);
  const uint8_t* white = PixelAt(picture, 180, 25);
  EXPECT_NEAR(white[0], 128, 2) << "premultiplied: white at half alpha is half grey";
  EXPECT_NEAR(white[3], 128, 2);
}

TEST(PictureDecodeTest, ASmallPictureIsNeverScaledUpAndKeepsItsAlphaWhenNotPremultiplied) {
  const std::vector<uint8_t> png = TwoTonePng(40, 20);
  const PictureDecodeResult result = DecodePictureBytes(png.data(), png.size(), "", 4096, 1'000'000, false);
  ASSERT_TRUE(result.picture) << result.detail;
  EXPECT_EQ(result.picture->width, 40);
  EXPECT_EQ(result.picture->height, 20);
  const uint8_t* white = PixelAt(*result.picture, 35, 10);
  EXPECT_EQ(white[0], 255);
  EXPECT_EQ(white[3], 128);
}

TEST(PictureDecodeTest, TooManyPixelsAreRefusedAndDamagedBytesAreUnreadable) {
  const std::vector<uint8_t> png = TwoTonePng(400, 100);
  const PictureDecodeResult big = DecodePictureBytes(png.data(), png.size(), "png", 4096, 400 * 100 - 1, true);
  EXPECT_FALSE(big.picture);
  EXPECT_EQ(big.failure, PictureDecodeFailure::TooLarge);

  const std::vector<uint8_t> junk = {'n', 'o', 't', ' ', 'a', ' ', 'p', 'i', 'c', 't', 'u', 'r', 'e'};
  const PictureDecodeResult bad = DecodePictureBytes(junk.data(), junk.size(), "", 4096, 1'000'000, true);
  EXPECT_FALSE(bad.picture);
  EXPECT_EQ(bad.failure, PictureDecodeFailure::Unreadable);

  const std::vector<uint8_t> cut(png.begin(), png.begin() + static_cast<long>(png.size() / 2));
  const PictureDecodeResult half = DecodePictureBytes(cut.data(), cut.size(), "png", 4096, 1'000'000, true);
  EXPECT_FALSE(half.picture);
  EXPECT_NE(half.failure, PictureDecodeFailure::None);
}

} // namespace
} // namespace pp::dude::platform
