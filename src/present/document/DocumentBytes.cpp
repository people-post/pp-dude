#include "present/document/DocumentBytes.h"

#include <algorithm>
#include <cctype>
#include <cstddef>

namespace pp::dude::present {
namespace {

std::string Lower(std::string_view text) {
  std::string lower(text);
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return lower;
}

std::optional<DocumentFormat> FormatOfMime(std::string_view mime) {
  const size_t params = mime.find(';');
  std::string type = Lower(mime.substr(0, params));
  while (!type.empty() && type.back() == ' ') {
    type.pop_back();
  }
  if (type == "application/pdf") {
    return DocumentFormat::Pdf;
  }
  if (type == "text/markdown" || type == "text/x-markdown") {
    return DocumentFormat::Markdown;
  }
  if (type == "text/plain") {
    return DocumentFormat::Text;
  }
  return std::nullopt;
}

std::optional<DocumentFormat> FormatOfName(std::string_view file_name) {
  const size_t dot = file_name.find_last_of('.');
  if (dot == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string extension = Lower(file_name.substr(dot + 1));
  if (extension == "pdf") {
    return DocumentFormat::Pdf;
  }
  if (extension == "md" || extension == "markdown") {
    return DocumentFormat::Markdown;
  }
  if (extension == "txt" || extension == "text") {
    return DocumentFormat::Text;
  }
  return std::nullopt;
}

/** Well-formed UTF-8 (no overlong forms, no surrogates, nothing past U+10FFFF) with no NUL. */
bool IsCleanUtf8(std::string_view text) {
  const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
  const size_t size = text.size();
  size_t i = 0;
  while (i < size) {
    const unsigned char lead = bytes[i];
    if (lead == 0) {
      return false;
    }
    if (lead < 0x80) {
      ++i;
      continue;
    }
    size_t length = 0;
    uint32_t point = 0;
    uint32_t smallest = 0;
    if ((lead & 0xE0) == 0xC0) {
      length = 2;
      point = lead & 0x1F;
      smallest = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
      length = 3;
      point = lead & 0x0F;
      smallest = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
      length = 4;
      point = lead & 0x07;
      smallest = 0x10000;
    } else {
      return false;
    }
    if (size - i < length) {
      return false;
    }
    for (size_t k = 1; k < length; ++k) {
      const unsigned char next = bytes[i + k];
      if ((next & 0xC0) != 0x80) {
        return false;
      }
      point = (point << 6) | (next & 0x3F);
    }
    if (point < smallest || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF)) {
      return false;
    }
    i += length;
  }
  return true;
}

void AppendUtf8(std::string& out, const uint32_t point) {
  if (point < 0x80) {
    out.push_back(static_cast<char>(point));
  } else if (point < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (point >> 6)));
    out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
  } else if (point < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (point >> 12)));
    out.push_back(static_cast<char>(0x80 | ((point >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (point >> 18)));
    out.push_back(static_cast<char>(0x80 | ((point >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((point >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
  }
}

/** UTF-16 after its byte order mark (`big_endian` says which) as UTF-8; none for a NUL or an odd last byte. */
std::optional<std::string> Utf16ToUtf8(std::string_view units, const bool big_endian) {
  if (units.size() % 2 != 0) {
    return std::nullopt;
  }
  const auto unit_at = [&units, big_endian](const size_t at) {
    const auto high = static_cast<unsigned char>(units[big_endian ? at : at + 1]);
    const auto low = static_cast<unsigned char>(units[big_endian ? at + 1 : at]);
    return static_cast<uint32_t>((high << 8) | low);
  };
  constexpr uint32_t kReplacement = 0xFFFD;
  std::string out;
  out.reserve(units.size() + units.size() / 2);
  for (size_t at = 0; at < units.size(); at += 2) {
    const uint32_t unit = unit_at(at);
    if (unit == 0) {
      return std::nullopt;
    }
    if (unit >= 0xD800 && unit <= 0xDBFF && at + 2 < units.size()) {
      const uint32_t next = unit_at(at + 2);
      if (next >= 0xDC00 && next <= 0xDFFF) {
        AppendUtf8(out, 0x10000 + ((unit - 0xD800) << 10) + (next - 0xDC00));
        at += 2;
        continue;
      }
    }
    AppendUtf8(out, unit >= 0xD800 && unit <= 0xDFFF ? kReplacement : unit);
  }
  return out;
}

} // namespace

std::optional<DocumentFormat> ReadableDocumentFormat(const std::string_view mime, const std::string_view file_name) {
  if (const auto by_mime = FormatOfMime(mime)) {
    return by_mime;
  }
  return FormatOfName(file_name);
}

uint64_t DocumentReadLimit(const DocumentFormat format) {
  return format == DocumentFormat::Pdf ? kPdfReadLimitBytes : kTextReadLimitBytes;
}

bool OverDocumentReadLimit(const DocumentFormat format, const uint64_t declared_bytes, const uint64_t stored_bytes) {
  const uint64_t limit = DocumentReadLimit(format);
  return declared_bytes > limit || stored_bytes > limit + kReadStoredOverheadSlack;
}

std::optional<std::string> DocumentTextOf(const DocumentFormat format, std::string bytes) {
  if (format == DocumentFormat::Pdf) {
    constexpr std::string_view kHeader = "%PDF-";
    constexpr size_t kHeaderWithin = 1024; // where it starts
    const size_t header = std::string_view(bytes).substr(0, kHeaderWithin + kHeader.size() - 1).find(kHeader);
    if (header == std::string_view::npos) {
      return std::nullopt;
    }
    return bytes;
  }
  const std::string_view view(bytes);
  if (view.substr(0, 2) == "\xFF\xFE") {
    return Utf16ToUtf8(view.substr(2), /*big_endian=*/false);
  }
  if (view.substr(0, 2) == "\xFE\xFF") {
    return Utf16ToUtf8(view.substr(2), /*big_endian=*/true);
  }
  if (view.substr(0, 3) == "\xEF\xBB\xBF") {
    bytes.erase(0, 3);
  }
  if (!IsCleanUtf8(bytes)) {
    return std::nullopt;
  }
  return bytes;
}

} // namespace pp::dude::present
