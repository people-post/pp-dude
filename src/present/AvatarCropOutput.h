#pragma once

#include "platform/ImageAffine.h"
#include "view/avatar/AvatarCropFrame.h"
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * For an `output_side` x `output_side` picture whose inscribed circle shows exactly what the crop page's circle shows:
 * output pixel coordinates -> source pixel coordinates (see ImageAffine). `output_side` below 1 is taken as 1.
 */
ImageAffine AvatarCropOutputAffine(const AvatarCropFrame& frame, int output_side);

} // namespace pp::dude::present
