#include "present/QrPng.h"

#include "view/QrSvg.h"
#include "platform/ImageEncode.h"

#include <SDL3/SDL.h>
#include <qrcodegen.hpp>

#include <algorithm>
#include <exception>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

constexpr int kQuietZone = kQrQuietZoneModules;

/**
 * The saved / shared picture: MEDIUM, because it passes through photo libraries, chat apps, JPEG recompression and
 * printing, which damage modules that a screen code never meets.
 */
constexpr qrcodegen::QrCode::Ecc kImageEcc = qrcodegen::QrCode::Ecc::MEDIUM;

} // namespace

Roe<std::vector<uint8_t>> QrPngBytes(const std::string& text, const int target_px) {
  try {
    const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(text.c_str(), kImageEcc);
    const int span = code.getSize() + 2 * kQuietZone;
    const int scale = std::max(1, target_px / span);
    const int side = span * scale;
    SDL_Surface* surface = SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGB24);
    if (!surface) {
      return Error("QR code: no picture memory");
    }
    auto* pixels = static_cast<uint8_t*>(surface->pixels);
    for (int y = 0; y < side; ++y) {
      uint8_t* row = pixels + static_cast<size_t>(y) * static_cast<size_t>(surface->pitch);
      for (int x = 0; x < side; ++x) {
        const bool dark = code.getModule(x / scale - kQuietZone, y / scale - kQuietZone); // false outside the code
        std::fill_n(row + static_cast<size_t>(x) * 3, 3, static_cast<uint8_t>(dark ? 0x00 : 0xff));
      }
    }
    Roe<std::vector<uint8_t>> png = EncodePngBytes(surface);
    SDL_DestroySurface(surface);
    return png;
  } catch (const std::exception& e) {
    return Error(std::string("QR code: ") + e.what());
  }
}

} // namespace pp::dude::present
