#include "platform/ProfileIconImagePrep.h"

#include "core/base/ImageMetadata.h"
#include "common/Logger.h"
#include "core/types/Localized.h"
#include "platform/ImageEncode.h"
#include "platform/ImageSampleAffine.h"
#include "platform/PictureDecode.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
#include "platform/types/Names.h"

namespace pp::dude::platform {

namespace {

constexpr int kJpegQualities[] = {85, 70, 55, 40, 30};

Error Unreadable(const std::string& detail) {
  return Error(detail).WithUser(Localized("settings.profile.photo_unreadable"));
}

Error TooLarge(const std::string& detail) {
  return Error(detail).WithUser(Localized("settings.profile.photo_too_large"));
}

/** The file extension in lower case, as SDL_image's type hint ("" for a content:// address without one). */
std::string TypeHint(const std::string& path) {
  const size_t dot = path.rfind('.');
  if (dot == std::string::npos || path.find('/', dot) != std::string::npos || path.size() - dot > 6) {
    return {};
  }
  std::string hint = path.substr(dot + 1);
  std::transform(hint.begin(), hint.end(), hint.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return hint;
}

/** Reads and decodes `path` upright; the caller owns the surface. */
Roe<SDL_Surface*> LoadUpright(const std::string& path, const ProfilePhotoLimits& limits) {
  // SDL IO, not a stat: Android's picker hands back content:// addresses only SDL can open.
  SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
  if (!io) {
    return Unreadable(std::string("Failed to read image: ") + (SDL_GetError() ? SDL_GetError() : "unknown error"));
  }
  const Sint64 file_size = SDL_GetIOSize(io);
  if (file_size > 0 && static_cast<uint64_t>(file_size) > limits.max_file_bytes) {
    SDL_CloseIO(io);
    return TooLarge("Image file is too large: " + std::to_string(file_size) + " bytes");
  }
  size_t size = 0;
  void* file = SDL_LoadFile_IO(io, &size, true);
  if (!file) {
    return Unreadable(std::string("Failed to read image: ") + (SDL_GetError() ? SDL_GetError() : "unknown error"));
  }
  if (size > limits.max_file_bytes) {
    SDL_free(file);
    return TooLarge("Image file is too large: " + std::to_string(size) + " bytes");
  }
  PictureDecodeFailure failure = PictureDecodeFailure::None;
  std::string detail;
  SDL_Surface* upright = DecodeUprightWithin(static_cast<const uint8_t*>(file), size, TypeHint(path).c_str(),
                                             limits.max_pixels, &failure, &detail);
  SDL_free(file);
  if (!upright) {
    return failure == PictureDecodeFailure::TooLarge ? TooLarge(detail) : Unreadable(detail);
  }
  return upright;
}

} // namespace

Roe<ProfilePhotoPreview> DecodeProfilePhotoPreview(const std::string& path, const int max_edge,
                                                   const ProfilePhotoLimits limits) {
  if (path.empty()) {
    return Error("Image path is required");
  }
  auto upright = LoadUpright(path, limits);
  if (!upright) {
    return upright.error();
  }
  std::optional<DecodedPicture> rgba = ScaledRgba(upright.value(), max_edge, /*premultiply=*/false);
  SDL_DestroySurface(upright.value());
  if (!rgba) {
    return Unreadable("Failed to scale or convert the preview");
  }
  ProfilePhotoPreview preview;
  preview.full_width = rgba->full_width;
  preview.full_height = rgba->full_height;
  preview.width = rgba->width;
  preview.height = rgba->height;
  preview.rgba = std::move(rgba->rgba);
  return preview;
}

Roe<EncodedProfileIcon> PrepareProfileIconFromFile(const std::string& path, const size_t max_bytes,
                                                   const int max_dimension, const std::optional<SDL_Rect> crop,
                                                   const std::optional<ProfileIconCrop> affine_crop,
                                                   const ProfilePhotoLimits limits) {
  if (path.empty()) {
    return Error("Image path is required");
  }
  if (crop && affine_crop) {
    logging::getLogger("ProfileIconPrep").warning << "Both a rectangle crop and an affine crop were passed";
    return Unreadable("Pass either a rectangle crop or an affine crop, not both");
  }
  auto loaded = LoadUpright(path, limits);
  if (!loaded) {
    return loaded.error();
  }
  SDL_Surface* upright = loaded.value();

  SDL_Surface* cropped = nullptr;
  if (affine_crop) {
    cropped = SampleAffine(upright, affine_crop->side, affine_crop->affine);
  } else {
    const int side = std::min(upright->w, upright->h);
    const SDL_Rect area = crop ? *crop : SDL_Rect{(upright->w - side) / 2, (upright->h - side) / 2, side, side};
    cropped = CropSurface(upright, area);
  }
  SDL_DestroySurface(upright);
  if (!cropped) {
    return Unreadable("Profile icon crop is outside the image");
  }

  SDL_Surface* scaled = ScaleToMaxDimension(cropped, max_dimension);
  SDL_DestroySurface(cropped);
  if (!scaled) {
    return Error("Failed to scale profile icon image");
  }

  EncodedProfileIcon prepared;
  if (SurfaceHasAlpha(scaled)) {
    auto png = EncodePngBytes(scaled);
    SDL_DestroySurface(scaled);
    if (!png) {
      return png.error();
    }
    if (png.value().size() > max_bytes) {
      return TooLarge("Profile icon is too large after PNG encoding");
    }
    prepared.bytes = std::move(png.value());
    prepared.content_type = "image/png";
    prepared.kind = "image/png";
    prepared.file_extension = "png";
    return prepared;
  }

  for (const int quality : kJpegQualities) {
    auto jpeg = EncodeJpegBytes(scaled, quality);
    if (!jpeg) {
      continue;
    }
    if (jpeg.value().size() <= max_bytes) {
      prepared.bytes = std::move(jpeg.value());
      prepared.content_type = "image/jpeg";
      prepared.kind = "image/jpeg";
      prepared.file_extension = "jpg";
      SDL_DestroySurface(scaled);
      return prepared;
    }
  }

  SDL_DestroySurface(scaled);
  return TooLarge("Profile icon is too large after JPEG encoding");
}

} // namespace pp::dude::platform
