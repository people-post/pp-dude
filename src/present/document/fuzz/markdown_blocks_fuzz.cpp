// libFuzzer: the markdown reader (MarkdownBlocks) on any bytes, as DocumentBlocksOf reads a checked file.
#include "present/document/DocumentBlocks.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  (void)pp::dude::present::MarkdownBlocks(std::string_view(reinterpret_cast<const char*>(data), size));
  return 0;
}
