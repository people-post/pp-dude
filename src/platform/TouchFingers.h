#pragma once

#include <cstdint>
#include <vector>

namespace pp::dude::platform {

/** The fingers down on a touch screen now (not a trackpad's): their ids, as the pointer events carry them. */
std::vector<uint64_t> TouchScreenFingersDown();

} // namespace pp::dude::platform
