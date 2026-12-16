#include "view/QrSvg.h"

#include <qrcodegen.hpp>

#include <algorithm>
#include <exception>
#include <sstream>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

constexpr int kQuietZone = kQrQuietZoneModules;

/**
 * On screen: error correction LOW, the least redundancy, so the fewest modules and the biggest ones for the same drawn
 * size. Every scanner reads any level, and the payload is unchanged, so this is not a format anyone has to agree on.
 */
constexpr qrcodegen::QrCode::Ecc kScreenEcc = qrcodegen::QrCode::Ecc::LOW;

/**
 * A binary payload (the link handshake's offer and reply, over a kilobyte each): LOW, like every code on a screen, for the
 * biggest modules the size allows (the offer 1202 bytes: version 25, 117 modules; the longest reply 1365 bytes: version
 * 26, 121 modules; at MEDIUM they were 29 and 30). Every scanner reads any level and the bytes are the same, so it is not
 * a format anyone must agree on (docs/contracts/LINK_DEVICE.md: a presentation parameter).
 */
constexpr qrcodegen::QrCode::Ecc kBinaryEcc = qrcodegen::QrCode::Ecc::LOW;

} // namespace

int QrPhoneDisplayDp(const float page_width_dp, const float page_height_dp) {
  const int by_width = std::clamp(static_cast<int>(page_width_dp) - 2 * kQrPhoneSideMarginDp, 1, kQrPhoneMaxDp);
  const int by_height = std::max(kQrPhoneMinDp, static_cast<int>(page_height_dp) - kQrPhoneReservedHeightDp);
  return std::min(by_width, by_height);
}

int QrPhoneLinkDisplayDp(const float page_width_dp, const float page_height_dp) {
  const int by_width = std::max(1, static_cast<int>(page_width_dp) - kQrLinkPhoneMarginsDp);
  const int by_height = std::max(kQrPhoneMinDp, static_cast<int>(page_height_dp) - kQrPhoneReservedHeightDp);
  return std::min(by_width, by_height);
}

namespace {

/** The code's dark modules in the view box, a white square behind them. */
std::string SvgOf(const qrcodegen::QrCode& code) {
  const int size = code.getSize();
  const int span = size + 2 * kQuietZone;
  std::ostringstream svg;
  svg << "<rect width=\"" << kQrSvgViewBox << "\" height=\"" << kQrSvgViewBox << "\" fill=\"#ffffff\"/>";
  svg << "<g transform=\"scale(" << static_cast<double>(kQrSvgViewBox) / span << ")\">";
  svg << "<path fill=\"#000000\" shape-rendering=\"crispEdges\" d=\"";
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      if (code.getModule(x, y)) {
        svg << 'M' << x + kQuietZone << ' ' << y + kQuietZone << "h1v1h-1z";
      }
    }
  }
  svg << "\"/></g>";
  return svg.str();
}

} // namespace

Roe<std::string> QrSvgContent(const std::string& text, QrShape* shape) {
  try {
    const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(text.c_str(), kScreenEcc);
    if (shape != nullptr) {
      *shape = QrShape{code.getVersion(), code.getSize(), static_cast<int>(text.size())};
    }
    return SvgOf(code);
  } catch (const std::exception& e) {
    return Error(std::string("QR code: ") + e.what()); // text too long for any version
  }
}

Roe<std::string> QrSvgContentBinary(const std::span<const uint8_t> bytes, QrShape* shape) {
  try {
    const std::vector<uint8_t> data(bytes.begin(), bytes.end());
    const qrcodegen::QrCode code = qrcodegen::QrCode::encodeBinary(data, kBinaryEcc);
    if (shape != nullptr) {
      *shape = QrShape{code.getVersion(), code.getSize(), static_cast<int>(data.size())};
    }
    return SvgOf(code);
  } catch (const std::exception& e) {
    return Error(std::string("QR code: ") + e.what()); // too long for any version
  }
}

} // namespace pp::dude::view
