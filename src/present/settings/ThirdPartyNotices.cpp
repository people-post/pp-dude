#include "present/settings/ThirdPartyNotices.h"

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr std::string_view kMarkerOpen = "<!-- third-party-notices: ";
constexpr std::string_view kMarkerClose = " -->";

bool StartsWith(std::string_view text, std::string_view prefix) {
  return text.substr(0, prefix.size()) == prefix;
}

bool IsFence(std::string_view line) {
  return StartsWith(line, "```") || StartsWith(line, "~~~");
}

/** Calls `visit(line, begin, end)` for each line; `end` excludes the newline. */
template <typename Visit>
void ForEachLine(std::string_view text, Visit visit) {
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    std::string_view line = text.substr(at, end - at);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    visit(line, at, end);
    at = end + 1;
  }
}

std::string Trim(std::string_view text) {
  const size_t first = text.find_first_not_of(" \t");
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = text.find_last_not_of(" \t");
  return std::string(text.substr(first, last - first + 1));
}

/** Outside a fence: a list line or a "#### `file`" heading without its Markdown marks. */
std::string Plain(std::string_view line) {
  if (StartsWith(line, "#### ")) {
    line.remove_prefix(5);
  }
  std::string out;
  out.reserve(line.size());
  for (size_t i = 0; i < line.size(); ++i) {
    if (line[i] == '`') {
      continue;
    }
    if (line[i] == '*' && i + 1 < line.size() && line[i + 1] == '*') {
      ++i;
      continue;
    }
    out.push_back(line[i]);
  }
  return out;
}

} // namespace

std::vector<ThirdPartyNotice> IndexThirdPartyNotices(const std::string_view joined) {
  std::vector<ThirdPartyNotice> out;
  std::string part;
  bool fenced = false;
  bool shipped = false;
  bool open = false; // the last entry of `out` is still collecting its lines
  ForEachLine(joined, [&](const std::string_view line, const size_t begin, const size_t end) {
    if (IsFence(line)) {
      fenced = !fenced;
      return;
    }
    const bool marker = !fenced && StartsWith(line, kMarkerOpen);
    const bool heading = !fenced && (StartsWith(line, "# ") || StartsWith(line, "## ") || StartsWith(line, "### "));
    if (!marker && !heading) {
      return;
    }
    if (open) {
      out.back().end = begin;
      open = false;
    }
    if (marker) {
      std::string_view name = line.substr(kMarkerOpen.size());
      if (const size_t close = name.rfind(kMarkerClose); close != std::string_view::npos) {
        name = name.substr(0, close);
      }
      part = Trim(name);
      shipped = false;
    } else if (StartsWith(line, "## ")) {
      shipped = Trim(line.substr(3)) == "Shipped";
    } else if (StartsWith(line, "# ")) {
      shipped = false;
    } else if (shipped) {
      ThirdPartyNotice notice;
      notice.part = part;
      notice.name = Trim(line.substr(4));
      notice.begin = std::min(end + 1, joined.size());
      notice.end = joined.size();
      out.push_back(std::move(notice));
      open = true;
    }
  });
  return out;
}

std::vector<std::string> ThirdPartyNoticeParagraphs(const std::string_view section) {
  std::vector<std::string> out;
  std::string current;
  bool fenced = false;
  const auto flush = [&]() {
    if (!current.empty()) {
      out.push_back(std::move(current));
      current.clear();
    }
  };
  ForEachLine(section, [&](const std::string_view line, size_t, size_t) {
    if (IsFence(line)) {
      flush();
      fenced = !fenced;
      return;
    }
    if (line.find_first_not_of(" \t") == std::string_view::npos) {
      flush();
      return;
    }
    if (!fenced && StartsWith(line, "#### ")) {
      flush();
      out.push_back(Plain(line));
      return;
    }
    if (!current.empty()) {
      current.push_back('\n');
    }
    current += fenced ? std::string(line) : Plain(line);
  });
  flush();
  return out;
}

} // namespace pp::dude::present
