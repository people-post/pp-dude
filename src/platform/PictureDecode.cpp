#include "platform/PictureDecode.h"

#include "core/base/ImageMetadata.h"
#include "platform/ImageEncode.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>
#include <vector>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

std::string SdlError() {
  const char* error = SDL_GetError();
  return error && *error ? error : "unknown error";
}

std::string SizeText(const int64_t width, const int64_t height) {
  return std::to_string(width) + "x" + std::to_string(height);
}

} // namespace

SDL_Surface* DecodeUprightWithin(const uint8_t* bytes, const size_t size, const char* type_hint,
                                 const int64_t max_pixels, PictureDecodeFailure* failure, std::string* detail) {
  const auto fail = [failure, detail](const PictureDecodeFailure why, std::string what) -> SDL_Surface* {
    if (failure) {
      *failure = why;
    }
    if (detail) {
      *detail = std::move(what);
    }
    return nullptr;
  };
  if (!bytes || size == 0) {
    return fail(PictureDecodeFailure::Unreadable, "no bytes");
  }
  // The size is in the head of the file: a huge picture is refused before it is decoded to memory.
  const std::vector<uint8_t> head(bytes, bytes + std::min(size, kImageHeaderReadBytes));
  if (const auto header = ReadImageHeaderBytes(head);
      header && static_cast<int64_t>(header->width) * header->height > max_pixels) {
    return fail(PictureDecodeFailure::TooLarge, "Image is too large: " + SizeText(header->width, header->height));
  }
  SDL_Surface* upright = DecodeImageUpright(bytes, size, type_hint ? type_hint : "");
  if (!upright) {
    return fail(PictureDecodeFailure::Unreadable, "Failed to decode image: " + SdlError());
  }
  if (static_cast<int64_t>(upright->w) * upright->h > max_pixels) { // the head said nothing, or less
    const std::string what = "Image is too large: " + SizeText(upright->w, upright->h);
    SDL_DestroySurface(upright);
    return fail(PictureDecodeFailure::TooLarge, what);
  }
  if (failure) {
    *failure = PictureDecodeFailure::None;
  }
  return upright;
}

std::optional<DecodedPicture> ScaledRgba(SDL_Surface* source, const int max_edge, const bool premultiply) {
  if (!source) {
    return std::nullopt;
  }
  DecodedPicture picture;
  picture.full_width = source->w;
  picture.full_height = source->h;
  SDL_Surface* scaled = ScaleToMaxDimension(source, max_edge);
  if (!scaled) {
    return std::nullopt;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(scaled, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(scaled); // always a new surface (a copy when already small)
  if (!rgba) {
    return std::nullopt;
  }
  picture.width = rgba->w;
  picture.height = rgba->h;
  const size_t row_bytes = static_cast<size_t>(rgba->w) * 4;
  picture.rgba.resize(row_bytes * rgba->h);
  for (int y = 0; y < rgba->h; ++y) {
    std::copy_n(static_cast<const uint8_t*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch, row_bytes,
                picture.rgba.begin() + static_cast<ptrdiff_t>(static_cast<size_t>(y) * row_bytes));
  }
  SDL_DestroySurface(rgba);
  if (premultiply) {
    for (size_t at = 0; at + 3 < picture.rgba.size(); at += 4) {
      const unsigned alpha = picture.rgba[at + 3];
      if (alpha != 255) {
        for (size_t channel = 0; channel < 3; ++channel) {
          picture.rgba[at + channel] = static_cast<uint8_t>((picture.rgba[at + channel] * alpha + 127) / 255);
        }
      }
    }
  }
  return picture;
}

PictureDecodeResult DecodePictureBytes(const uint8_t* bytes, const size_t size, const char* type_hint,
                                       const int max_edge, const int64_t max_pixels, const bool premultiply) {
  PictureDecodeResult result;
  SDL_Surface* upright = DecodeUprightWithin(bytes, size, type_hint, max_pixels, &result.failure, &result.detail);
  if (!upright) {
    return result;
  }
  result.picture = ScaledRgba(upright, max_edge, premultiply);
  SDL_DestroySurface(upright);
  if (!result.picture) {
    result.failure = PictureDecodeFailure::Unreadable;
    result.detail = "Failed to scale or convert the picture: " + SdlError();
  }
  return result;
}

} // namespace pp::dude::platform
