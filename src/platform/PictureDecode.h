#pragma once

#include <SDL3/SDL_surface.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::platform {

/** Why a picture's bytes gave no picture. */
enum class PictureDecodeFailure {
  None,
  /** More pixels than allowed: refused from the header before decoding when it says, else after. */
  TooLarge,
  /** Not a picture this build decodes (HEIC and WebP are not), or damaged. */
  Unreadable,
};

/**
 * Decodes a picture file's bytes the right way up (DecodeImageUpright: EXIF orientation applied), refusing one of more
 * than `max_pixels` before it is decoded when its header says its size (ReadImageHeaderBytes), else after. `type_hint`
 * is SDL_image's ("jpg", "png", "" to sniff). The caller owns the surface; null with `failure` (and `detail`, for the
 * log) set. Any thread.
 */
SDL_Surface* DecodeUprightWithin(const uint8_t* bytes, size_t size, const char* type_hint, int64_t max_pixels,
                                 PictureDecodeFailure* failure, std::string* detail);

/** A picture decoded for showing: the original's size and a copy of at most a long side's pixels. */
struct DecodedPicture {
  int full_width = 0;
  int full_height = 0;
  int width = 0;
  int height = 0;
  /** RGBA, width * height * 4 bytes, rows top to bottom; premultiplied by alpha when asked. */
  std::vector<uint8_t> rgba;
};

/**
 * `source` (not taken) scaled so its long side is at most `max_edge` (never up) and copied out as RGBA, premultiplied
 * when `premultiply` (what a texture made from memory takes); none when SDL could not scale or convert it.
 */
std::optional<DecodedPicture> ScaledRgba(SDL_Surface* source, int max_edge, bool premultiply);

struct PictureDecodeResult {
  std::optional<DecodedPicture> picture;
  PictureDecodeFailure failure = PictureDecodeFailure::None;
  std::string detail;
};

/** DecodeUprightWithin, then ScaledRgba: a received picture's bytes as the in-app viewer shows them. Any thread. */
PictureDecodeResult DecodePictureBytes(const uint8_t* bytes, size_t size, const char* type_hint, int max_edge,
                                       int64_t max_pixels, bool premultiply);

} // namespace pp::dude::platform
