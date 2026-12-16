#pragma once

#include "view/QrDisplay.h"
#include "view/QrSvg.h"
#include "common/PbrCompat.h"

namespace pbr {

/** Writes one `qr.shown` metrics line: the code's version, modules, error correction level, text bytes and pixels. */
void ReportQrShown(const QrShape& shape, const QrDisplay& display);

} // namespace pbr
