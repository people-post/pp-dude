// libFuzzer: the markdown reader (MarkdownBlocks) on any bytes, as DocumentBlocksOf reads a checked file, its blocks
// and the page's markup of them checked (BlockChecks.h).
#include "present/document/DocumentBlocks.h"
#include "present/document/fuzz/BlockChecks.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  pp::dude::present::fuzz::CheckBlocks(
      pp::dude::present::MarkdownBlocks(std::string_view(reinterpret_cast<const char*>(data), size)));
  return 0;
}
