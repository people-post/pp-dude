#include "present/QrShownMetrics.h"

#include "common/Metrics.h"
#include "present/types/Names.h"

namespace pp::dude::present {

void ReportQrShown(const QrShape& shape, const QrDisplay& display) {
  logging::MetricsLine("qr.shown")
      .Add("version", shape.version)
      .Add("modules", shape.modules)
      .Add("ec", "L")
      .Add("bytes", shape.bytes)
      .Add("px", display.side_px)
      .Emit();
}

} // namespace pp::dude::present
