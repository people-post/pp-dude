// libFuzzer: a received file's bytes checked against its type (DocumentTextOf: the PDF header, UTF-8, UTF-16 and its
// conversion, HTML's windows-1252). The first byte picks the format; the rest are the file. Whatever comes back is
// clean UTF-8 for text, Markdown and HTML.
#include "present/document/DocumentBytes.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  using pp::dude::present::DocumentFormat;
  if (size == 0) {
    return 0;
  }
  constexpr DocumentFormat kFormats[] = {DocumentFormat::Text, DocumentFormat::Markdown, DocumentFormat::Pdf,
                                         DocumentFormat::Html};
  const DocumentFormat format = kFormats[data[0] % 4];
  std::string bytes(reinterpret_cast<const char*>(data + 1), size - 1);
  const auto text = pp::dude::present::DocumentTextOf(format, bytes);
  if (text && format != DocumentFormat::Pdf) {
    // A converted text is checked again: it must pass as it is (no NUL, well-formed), else the conversion is wrong. A
    // byte order mark is put in front, as the check takes one off (the text itself may start with one).
    const auto again = pp::dude::present::DocumentTextOf(DocumentFormat::Text, "\xEF\xBB\xBF" + *text);
    if (!again || *again != *text) {
      std::abort();
    }
  }
  return 0;
}
