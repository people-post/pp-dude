#include "present/RelayWords.h"

#include "core/base/Iso8601.h"
#include "i18n/LocalizationService.h"

#include <array>
#include <cstdio>
#include "present/types/Names.h"

namespace pp::dude::present {

std::string NodeRelayDay(const int64_t unix_ms) {
  return FormatIso8601UnixMs(unix_ms).substr(0, 10);
}

std::string RelayCreditsText(const uint64_t amount) {
  return Tr("settings.relay_pay.credits", {{"amount", std::to_string(amount)}});
}

std::string ByteSizeText(const uint64_t bytes) {
  static constexpr std::array<const char*, 5> kUnits = {"B", "KB", "MB", "GB", "TB"};
  double size = static_cast<double>(bytes);
  size_t unit = 0;
  while (size >= 1000.0 && unit + 1 < kUnits.size()) {
    size /= 1000.0;
    ++unit;
  }
  std::array<char, 32> text{};
  if (unit == 0 || size >= 10.0) {
    std::snprintf(text.data(), text.size(), "%.0f %s", size, kUnits[unit]);
  } else {
    std::snprintf(text.data(), text.size(), "%.1f %s", size, kUnits[unit]);
  }
  return text.data();
}

} // namespace pp::dude::present
