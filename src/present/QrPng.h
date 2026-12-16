#pragma once

#include "common/Error.h"

#include <cstdint>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** The longest edge, in pixels, QrPngBytes aims for. */
inline constexpr int kQrPngTargetPx = 1024;

/**
 * The same text as a PNG (black modules on white, the same quiet zone) for saving or sharing as a picture, with error
 * correction M (it gets recompressed and printed): every module is a whole number of pixels square, as many as fit in
 * about `target_px`, so the edges stay sharp.
 */
Roe<std::vector<uint8_t>> QrPngBytes(const std::string& text, int target_px = kQrPngTargetPx);

} // namespace pp::dude::present
