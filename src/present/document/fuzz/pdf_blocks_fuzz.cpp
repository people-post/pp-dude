// libFuzzer: the PDF reader through its entry point (DocumentBlocksOf with DocumentFormat::Pdf), on any bytes: every
// loop and buffer is bounded whatever the file says (IR005).
#include "present/document/DocumentBlocks.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  (void)pp::dude::present::DocumentBlocksOf(pp::dude::present::DocumentFormat::Pdf,
                                            std::string_view(reinterpret_cast<const char*>(data), size));
  return 0;
}
