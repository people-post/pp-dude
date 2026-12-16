#include "present/AvatarCropOutput.h"

#include <algorithm>
#include <cmath>
#include "present/types/Names.h"

namespace pp::dude::present {

ImageAffine AvatarCropOutputAffine(const AvatarCropFrame& frame, const int output_side) {
  const double w = frame.image_w();
  const double h = frame.image_h();
  const double d = frame.viewport_diameter();
  const double theta = frame.theta();
  const AvatarCropFrame::Point c = frame.centre();
  const double n = static_cast<double>(std::max(1, output_side));
  // Screen dp per image pixel (the frame's sizes are already at least 1).
  const double k = frame.scale() * d / std::min(w, h);
  // Output (u, v) -> screen q = (u - N/2, v - N/2) * D / N (the output's inscribed circle is the screen's circle) ->
  // image p = c + R(-theta) q / k -> source pixel X = p + (w/2, h/2). Linear part: R(-theta) * (D / (N k)).
  const double m = d / (n * k);
  const double cs = std::cos(theta);
  const double sn = std::sin(theta);
  // R(-theta) = [cos, sin; -sin, cos].
  ImageAffine a;
  a.xu = m * cs;
  a.xv = m * sn;
  a.yu = -m * sn;
  a.yv = m * cs;
  const double half = n / 2.0;
  a.x0 = c.x + w / 2.0 - (a.xu * half + a.xv * half);
  a.y0 = c.y + h / 2.0 - (a.yu * half + a.yv * half);
  return a;
}

} // namespace pp::dude::present
