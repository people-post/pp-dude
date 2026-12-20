#include "present/document/PdfFilters.h"

#include <zlib.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace pp::dude::present {
namespace {

constexpr size_t kMaxRowBytes = 1u << 20; // a predictor's row: wider is no text stream's

/** Appends what the budget allows; false once it is spent. */
bool Put(std::string& out, const char* data, const size_t size, PdfBudget& budget) {
  const size_t kept = std::min(size, budget.decoded_bytes);
  out.append(data, kept);
  budget.decoded_bytes -= kept;
  return kept == size && budget.decoded_bytes > 0;
}

bool PutByte(std::string& out, const char byte, PdfBudget& budget) {
  return Put(out, &byte, 1, budget);
}

/** zlib (or, when its header is broken, raw deflate); what came before an error is kept. */
void Inflate(const std::string_view in, std::string& out, PdfBudget& budget, const bool raw) {
  z_stream z{};
  if (in.size() > UINT_MAX || inflateInit2(&z, raw ? -MAX_WBITS : MAX_WBITS) != Z_OK) {
    return;
  }
  z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
  z.avail_in = static_cast<uInt>(in.size());
  char chunk[16384];
  int result = Z_OK;
  while (result == Z_OK) {
    z.next_out = reinterpret_cast<Bytef*>(chunk);
    z.avail_out = sizeof(chunk);
    result = inflate(&z, Z_NO_FLUSH);
    const size_t produced = sizeof(chunk) - z.avail_out;
    if (!Put(out, chunk, produced, budget)) {
      break;
    }
    if (produced == 0 && z.avail_in == 0) {
      break; // the data ended before the stream did
    }
  }
  inflateEnd(&z);
}

void Flate(const std::string_view in, std::string& out, PdfBudget& budget) {
  const size_t before = out.size();
  Inflate(in, out, budget, false);
  if (out.size() == before && in.size() >= 2 && budget.decoded_bytes > 0) {
    Inflate(in.substr(2), out, budget, true); // a deflate stream whose zlib header is wrong
  }
}

/** LZW as PDF writes it: 9 to 12 bit codes, 256 clears the table, 257 ends; `early` (EarlyChange) widens a code early. */
void Lzw(const std::string_view in, std::string& out, PdfBudget& budget, const bool early) {
  constexpr int kClear = 256;
  constexpr int kEnd = 257;
  constexpr int kMaxCodes = 4096;
  std::vector<int> prefix(kMaxCodes, -1);
  std::vector<unsigned char> suffix(kMaxCodes, 0);
  std::vector<int> length(kMaxCodes, 1);
  for (int i = 0; i < 256; ++i) {
    suffix[i] = static_cast<unsigned char>(i);
  }
  int next = 258;
  int width = 9;
  int previous = -1;
  uint32_t buffer = 0;
  int bits = 0;
  std::string word;
  const auto emit = [&](const int code) {
    word.assign(static_cast<size_t>(length[code]), '\0');
    for (int c = code, i = length[code] - 1; c >= 0 && i >= 0; c = prefix[c], --i) {
      word[static_cast<size_t>(i)] = static_cast<char>(suffix[c]);
    }
    return Put(out, word.data(), word.size(), budget);
  };
  for (const char byte : in) {
    buffer = (buffer << 8) | static_cast<unsigned char>(byte);
    bits += 8;
    while (bits >= width) {
      const int code = static_cast<int>((buffer >> (bits - width)) & ((1u << width) - 1));
      bits -= width;
      if (code == kClear) {
        next = 258;
        width = 9;
        previous = -1;
        continue;
      }
      if (code == kEnd) {
        return;
      }
      if (previous < 0) {
        if (code > 255 || !emit(code)) {
          return;
        }
        previous = code;
        continue;
      }
      int first;
      if (code < next) {
        if (!emit(code)) {
          return;
        }
        first = static_cast<unsigned char>(word[0]);
      } else if (code == next) {
        // The code being made: the previous word and its own first byte.
        int c = previous;
        while (prefix[c] >= 0) {
          c = prefix[c];
        }
        first = suffix[c];
        if (next < kMaxCodes) {
          prefix[next] = previous;
          suffix[next] = static_cast<unsigned char>(first);
          length[next] = length[previous] + 1;
        }
        if (!emit(code)) {
          return;
        }
        previous = code;
        if (next < kMaxCodes) {
          ++next;
        }
        if (next + (early ? 1 : 0) >= (1 << width) && width < 12) {
          ++width;
        }
        continue;
      } else {
        return; // a code not made yet: broken
      }
      if (next < kMaxCodes) {
        prefix[next] = previous;
        suffix[next] = static_cast<unsigned char>(first);
        length[next] = length[previous] + 1;
        ++next;
      }
      if (next + (early ? 1 : 0) >= (1 << width) && width < 12) {
        ++width;
      }
      previous = code;
    }
  }
}

void Ascii85(const std::string_view in, std::string& out, PdfBudget& budget) {
  uint32_t group = 0;
  int count = 0;
  for (size_t i = 0; i < in.size(); ++i) {
    const char c = in[i];
    if (c == '~') {
      break; // ~>
    }
    if (c == 'z' && count == 0) {
      if (!Put(out, "\0\0\0\0", 4, budget)) {
        return;
      }
      continue;
    }
    if (c < '!' || c > 'u') {
      continue; // whitespace and anything not a digit
    }
    group = group * 85 + static_cast<uint32_t>(c - '!');
    if (++count == 5) {
      const char bytes[4] = {static_cast<char>(group >> 24), static_cast<char>(group >> 16),
                             static_cast<char>(group >> 8), static_cast<char>(group)};
      if (!Put(out, bytes, 4, budget)) {
        return;
      }
      group = 0;
      count = 0;
    }
  }
  if (count > 1) {
    // A short last group: padded with the highest digit, its count - 1 bytes kept.
    for (int i = count; i < 5; ++i) {
      group = group * 85 + 84;
    }
    const char bytes[4] = {static_cast<char>(group >> 24), static_cast<char>(group >> 16),
                           static_cast<char>(group >> 8), static_cast<char>(group)};
    (void)Put(out, bytes, static_cast<size_t>(count - 1), budget);
  }
}

void AsciiHex(const std::string_view in, std::string& out, PdfBudget& budget) {
  int high = -1;
  for (const char c : in) {
    if (c == '>') {
      break;
    }
    int value = -1;
    if (c >= '0' && c <= '9') {
      value = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      value = c - 'a' + 10;
    } else if (c >= 'A' && c <= 'F') {
      value = c - 'A' + 10;
    }
    if (value < 0) {
      continue;
    }
    if (high < 0) {
      high = value;
    } else {
      if (!PutByte(out, static_cast<char>((high << 4) | value), budget)) {
        return;
      }
      high = -1;
    }
  }
  if (high >= 0) {
    (void)PutByte(out, static_cast<char>(high << 4), budget);
  }
}

void RunLength(const std::string_view in, std::string& out, PdfBudget& budget) {
  size_t i = 0;
  while (i < in.size()) {
    const auto n = static_cast<unsigned char>(in[i++]);
    if (n == 128) {
      return;
    }
    if (n < 128) {
      const size_t take = std::min<size_t>(n + 1u, in.size() - i);
      if (!Put(out, in.data() + i, take, budget)) {
        return;
      }
      i += take;
    } else if (i < in.size()) {
      const std::string run(257u - n, in[i++]);
      if (!Put(out, run.data(), run.size(), budget)) {
        return;
      }
    }
  }
}

int64_t Param(const PdfObject& params, const char* key, const int64_t fallback) {
  return params.IsDict() ? params.Get(key).Int(fallback) : fallback;
}

/** A Flate or LZW stream's predictor undone in place; false for parameters it cannot follow. */
bool Unpredict(std::string& data, const PdfObject& params) {
  const int64_t predictor = Param(params, "Predictor", 1);
  if (predictor <= 1) {
    return true;
  }
  const int64_t colors = Param(params, "Colors", 1);
  const int64_t bits = Param(params, "BitsPerComponent", 8);
  const int64_t columns = Param(params, "Columns", 1);
  if (colors < 1 || colors > 32 || (bits != 1 && bits != 2 && bits != 4 && bits != 8 && bits != 16) || columns < 1 ||
      columns > static_cast<int64_t>(kMaxRowBytes)) {
    return false;
  }
  const auto row = static_cast<size_t>((colors * bits * columns + 7) / 8);
  const auto pixel = static_cast<size_t>(std::max<int64_t>(1, colors * bits / 8));
  if (row > kMaxRowBytes) {
    return false;
  }
  if (predictor == 2) {
    if (bits != 8) {
      return false; // TIFF prediction of other depths: no text or cross-reference stream uses it
    }
    for (size_t start = 0; start + row <= data.size(); start += row) {
      for (size_t i = pixel; i < row; ++i) {
        data[start + i] = static_cast<char>(data[start + i] + data[start + i - pixel]);
      }
    }
    return true;
  }
  // PNG: each row starts with its filter's type.
  std::string out;
  out.reserve(data.size());
  std::string previous(row, '\0');
  std::string current(row, '\0');
  for (size_t at = 0; at + 1 + row <= data.size(); at += 1 + row) {
    const auto type = static_cast<unsigned char>(data[at]);
    for (size_t i = 0; i < row; ++i) {
      const int raw = static_cast<unsigned char>(data[at + 1 + i]);
      const int left = i >= pixel ? static_cast<unsigned char>(current[i - pixel]) : 0;
      const int up = static_cast<unsigned char>(previous[i]);
      const int up_left = i >= pixel ? static_cast<unsigned char>(previous[i - pixel]) : 0;
      int value = raw;
      switch (type) {
        case 1:
          value = raw + left;
          break;
        case 2:
          value = raw + up;
          break;
        case 3:
          value = raw + (left + up) / 2;
          break;
        case 4: {
          const int p = left + up - up_left;
          const int pa = std::abs(p - left);
          const int pb = std::abs(p - up);
          const int pc = std::abs(p - up_left);
          value = raw + (pa <= pb && pa <= pc ? left : (pb <= pc ? up : up_left));
          break;
        }
        default:
          break;
      }
      current[i] = static_cast<char>(value & 0xFF);
    }
    out += current;
    std::swap(previous, current);
  }
  data = std::move(out);
  return true;
}

} // namespace

bool PdfDecode(const std::string_view filter, const PdfObject& params, const std::string_view data, std::string& out,
               PdfBudget& budget) {
  if (filter == "FlateDecode" || filter == "Fl") {
    std::string decoded;
    Flate(data, decoded, budget);
    if (!Unpredict(decoded, params)) {
      return false;
    }
    out += decoded;
    return true;
  }
  if (filter == "LZWDecode" || filter == "LZW") {
    std::string decoded;
    Lzw(data, decoded, budget, Param(params, "EarlyChange", 1) != 0);
    if (!Unpredict(decoded, params)) {
      return false;
    }
    out += decoded;
    return true;
  }
  if (filter == "ASCII85Decode" || filter == "A85") {
    Ascii85(data, out, budget);
    return true;
  }
  if (filter == "ASCIIHexDecode" || filter == "AHx") {
    AsciiHex(data, out, budget);
    return true;
  }
  if (filter == "RunLengthDecode" || filter == "RL") {
    RunLength(data, out, budget);
    return true;
  }
  return false;
}

} // namespace pp::dude::present
