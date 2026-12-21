#include "present/RelayWords.h"

#include "core/base/Iso8601.h"
#include "i18n/LocalizationService.h"

#include "present/types/Names.h"

namespace pp::dude::present {

std::string NodeRelayDay(const int64_t unix_ms) {
  return FormatIso8601UnixMs(unix_ms).substr(0, 10);
}

std::string RelayCreditsText(const uint64_t amount) {
  return Tr("settings.relay_pay.credits", {{"amount", std::to_string(amount)}});
}

} // namespace pp::dude::present
