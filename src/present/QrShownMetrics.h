#pragma once

#include "view/QrDisplay.h"
#include "view/QrSvg.h"
#include "present/types/Names.h"

namespace pp::dude::present {

/** Writes one `qr.shown` metrics line: the code's version, modules, error correction level, text bytes and pixels. */
void ReportQrShown(const QrShape& shape, const QrDisplay& display);

} // namespace pp::dude::present
