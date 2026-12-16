#pragma once

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

using QrScanResultCallback = std::function<void(std::string)>;

/** App-bound scanning entry. The caller interprets the text; capture never executes its contents. */
struct ScanPorts {
  std::function<void(QrScanResultCallback)> scan_qr;
};

} // namespace pp::dude::present
