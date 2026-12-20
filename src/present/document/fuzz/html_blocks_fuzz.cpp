// libFuzzer: the HTML reader view (HtmlBlocks, projects/in-app-reader IR009) on any bytes, as DocumentBlocksOf reads a
// checked file; and the script check an empty view says.
#include "present/document/HtmlText.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string_view text(reinterpret_cast<const char*>(data), size);
  (void)pp::dude::present::HtmlBlocks(text);
  (void)pp::dude::present::HtmlHasScript(text);
  return 0;
}
