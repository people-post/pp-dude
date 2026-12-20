#include "present/document/HtmlText.h"

#include "present/document/SvgFigure.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace pp::dude::present {
namespace {

/** Open bold, italic or code marks counted at most (deeper ones keep their text, IR005). */
constexpr int kMaxMarkDepth = 32;

/** The elements the reader acts on; any other tag (span, a, b, font, a custom one) is ignored, its text kept. */
enum class Tag : uint8_t {
  Other,
  // Dropped with their content (Skip).
  Head,
  Template,
  Noscript,
  Object,
  Svg,
  Math,
  Canvas,
  Select,
  Button,
  Audio,
  Video,
  Map,
  // Raw text: their content is no markup, and is dropped up to their end tag.
  Script,
  Style,
  Title,
  Textarea,
  Xmp,
  Iframe,
  Noembed,
  Noframes,
  // Structure.
  Body,
  H1,
  H2,
  H3,
  H4,
  H5,
  H6,
  Ul,
  Ol,
  Menu,
  Li,
  Blockquote,
  Pre,
  Listing,
  Table,
  Caption,
  Tr,
  Td,
  Th,
  Block, ///< any other element that breaks a paragraph (p, div, section, dt, ...)
  // Void: no end tag, nothing inside.
  Br,
  Hr,
  Img,
  Embed,
  Input,
  Wbr,
  Count,
};

struct TagName {
  std::string_view name;
  Tag tag;
};

constexpr std::array kTagNames = {
    TagName{"head", Tag::Head},
    TagName{"template", Tag::Template},
    TagName{"noscript", Tag::Noscript},
    TagName{"object", Tag::Object},
    TagName{"applet", Tag::Object},
    TagName{"svg", Tag::Svg},
    TagName{"math", Tag::Math},
    TagName{"canvas", Tag::Canvas},
    TagName{"select", Tag::Select},
    TagName{"datalist", Tag::Select},
    TagName{"button", Tag::Button},
    TagName{"audio", Tag::Audio},
    TagName{"video", Tag::Video},
    TagName{"map", Tag::Map},
    TagName{"script", Tag::Script},
    TagName{"style", Tag::Style},
    TagName{"title", Tag::Title},
    TagName{"textarea", Tag::Textarea},
    TagName{"xmp", Tag::Xmp},
    TagName{"iframe", Tag::Iframe},
    TagName{"noembed", Tag::Noembed},
    TagName{"noframes", Tag::Noframes},
    TagName{"body", Tag::Body},
    TagName{"h1", Tag::H1},
    TagName{"h2", Tag::H2},
    TagName{"h3", Tag::H3},
    TagName{"h4", Tag::H4},
    TagName{"h5", Tag::H5},
    TagName{"h6", Tag::H6},
    TagName{"ul", Tag::Ul},
    TagName{"ol", Tag::Ol},
    TagName{"menu", Tag::Menu},
    TagName{"dir", Tag::Menu},
    TagName{"li", Tag::Li},
    TagName{"blockquote", Tag::Blockquote},
    TagName{"pre", Tag::Pre},
    TagName{"listing", Tag::Listing},
    TagName{"plaintext", Tag::Listing},
    TagName{"table", Tag::Table},
    TagName{"caption", Tag::Caption},
    TagName{"tr", Tag::Tr},
    TagName{"td", Tag::Td},
    TagName{"th", Tag::Th},
    TagName{"p", Tag::Block},
    TagName{"div", Tag::Block},
    TagName{"html", Tag::Block},
    TagName{"section", Tag::Block},
    TagName{"article", Tag::Block},
    TagName{"main", Tag::Block},
    TagName{"header", Tag::Block},
    TagName{"footer", Tag::Block},
    TagName{"nav", Tag::Block},
    TagName{"aside", Tag::Block},
    TagName{"address", Tag::Block},
    TagName{"figure", Tag::Block},
    TagName{"figcaption", Tag::Block},
    TagName{"details", Tag::Block},
    TagName{"summary", Tag::Block},
    TagName{"dialog", Tag::Block},
    TagName{"dl", Tag::Block},
    TagName{"dt", Tag::Block},
    TagName{"dd", Tag::Block},
    TagName{"form", Tag::Block},
    TagName{"fieldset", Tag::Block},
    TagName{"legend", Tag::Block},
    TagName{"center", Tag::Block},
    TagName{"hgroup", Tag::Block},
    TagName{"option", Tag::Block},
    TagName{"thead", Tag::Block},
    TagName{"tbody", Tag::Block},
    TagName{"tfoot", Tag::Block},
    TagName{"br", Tag::Br},
    TagName{"hr", Tag::Hr},
    TagName{"img", Tag::Img},
    TagName{"embed", Tag::Embed},
    TagName{"input", Tag::Input},
    TagName{"wbr", Tag::Wbr},
    TagName{"meta", Tag::Wbr},
    TagName{"link", Tag::Wbr},
    TagName{"base", Tag::Wbr},
    TagName{"source", Tag::Wbr},
    TagName{"track", Tag::Wbr},
    TagName{"param", Tag::Wbr},
    TagName{"area", Tag::Wbr},
    TagName{"col", Tag::Wbr},
};

Tag TagOf(const std::string_view lower_name) {
  for (const TagName& known : kTagNames) {
    if (known.name == lower_name) {
      return known.tag;
    }
  }
  return Tag::Other;
}

bool IsSkip(const Tag tag) {
  return tag >= Tag::Head && tag <= Tag::Map;
}
bool IsRawText(const Tag tag) {
  return tag >= Tag::Script && tag <= Tag::Noframes;
}
bool IsVoid(const Tag tag) {
  return tag >= Tag::Br && tag < Tag::Count;
}
bool IsHeading(const Tag tag) {
  return tag >= Tag::H1 && tag <= Tag::H6;
}
bool IsList(const Tag tag) {
  return tag == Tag::Ul || tag == Tag::Ol || tag == Tag::Menu;
}
bool IsPre(const Tag tag) {
  return tag == Tag::Pre || tag == Tag::Listing;
}
/** Belongs in a page's head: met there, it does not end the head. */
bool IsHeadContent(const Tag tag) {
  return tag == Tag::Other || tag == Tag::Wbr || tag == Tag::Noscript || tag == Tag::Template || IsRawText(tag);
}

char Lower(const char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}
bool IsAsciiAlpha(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
bool IsHtmlSpace(const char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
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

struct NamedReference {
  std::string_view name;
  uint32_t point;
};

/** The named references pages use most; any other is left as written. */
constexpr std::array kNamedReferences = {
    NamedReference{"amp", '&'},       NamedReference{"lt", '<'},        NamedReference{"gt", '>'},
    NamedReference{"quot", '"'},      NamedReference{"apos", '\''},     NamedReference{"nbsp", 0xA0},
    NamedReference{"copy", 0xA9},     NamedReference{"reg", 0xAE},      NamedReference{"trade", 0x2122},
    NamedReference{"hellip", 0x2026}, NamedReference{"mdash", 0x2014},  NamedReference{"ndash", 0x2013},
    NamedReference{"lsquo", 0x2018},  NamedReference{"rsquo", 0x2019},  NamedReference{"ldquo", 0x201C},
    NamedReference{"rdquo", 0x201D},  NamedReference{"sbquo", 0x201A},  NamedReference{"bdquo", 0x201E},
    NamedReference{"bull", 0x2022},   NamedReference{"middot", 0xB7},   NamedReference{"laquo", 0xAB},
    NamedReference{"raquo", 0xBB},    NamedReference{"deg", 0xB0},      NamedReference{"times", 0xD7},
    NamedReference{"divide", 0xF7},   NamedReference{"plusmn", 0xB1},   NamedReference{"euro", 0x20AC},
    NamedReference{"pound", 0xA3},    NamedReference{"yen", 0xA5},      NamedReference{"cent", 0xA2},
    NamedReference{"sect", 0xA7},     NamedReference{"para", 0xB6},     NamedReference{"shy", 0xAD},
    NamedReference{"iexcl", 0xA1},    NamedReference{"iquest", 0xBF},   NamedReference{"larr", 0x2190},
    NamedReference{"rarr", 0x2192},   NamedReference{"uarr", 0x2191},   NamedReference{"darr", 0x2193},
    NamedReference{"le", 0x2264},     NamedReference{"ge", 0x2265},     NamedReference{"ne", 0x2260},
    NamedReference{"minus", 0x2212},  NamedReference{"micro", 0xB5},    NamedReference{"frac12", 0xBD},
    NamedReference{"frac14", 0xBC},   NamedReference{"frac34", 0xBE},   NamedReference{"sup2", 0xB2},
    NamedReference{"sup3", 0xB3},     NamedReference{"ensp", 0x2002},   NamedReference{"emsp", 0x2003},
    NamedReference{"thinsp", 0x2009}, NamedReference{"zwnj", 0x200C},   NamedReference{"zwj", 0x200D},
    NamedReference{"dagger", 0x2020}, NamedReference{"Dagger", 0x2021}, NamedReference{"permil", 0x2030},
    NamedReference{"prime", 0x2032},  NamedReference{"Prime", 0x2033},  NamedReference{"check", 0x2713},
};

/** The references a page may write with no ';' (the old ones every browser still takes). */
constexpr std::array<std::string_view, 5> kLegacyReferences = {"amp", "lt", "gt", "quot", "nbsp"};

/** The code points windows-1252 puts at 0x80..0x9F, which a numeric reference there means too. */
constexpr std::array<uint16_t, 32> kWindows1252High = {0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                                       0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D,   0x017D, 0x8F,
                                                       0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                                       0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};

/**
 * The character reference at `text[at]` ('&'): appended to `out` with the length it took, or 0 (nothing appended) when
 * it is none, and the '&' is then plain text.
 */
size_t DecodeReference(const std::string_view text, const size_t at, std::string& out) {
  size_t i = at + 1;
  if (i < text.size() && text[i] == '#') {
    ++i;
    const bool hex = i < text.size() && (text[i] == 'x' || text[i] == 'X');
    if (hex) {
      ++i;
    }
    const size_t digits_at = i;
    uint32_t value = 0;
    while (i < text.size()) {
      const char c = text[i];
      uint32_t digit = 0;
      if (c >= '0' && c <= '9') {
        digit = static_cast<uint32_t>(c - '0');
      } else if (hex && c >= 'a' && c <= 'f') {
        digit = static_cast<uint32_t>(c - 'a' + 10);
      } else if (hex && c >= 'A' && c <= 'F') {
        digit = static_cast<uint32_t>(c - 'A' + 10);
      } else {
        break;
      }
      value = value > 0x10FFFF ? value : value * (hex ? 16 : 10) + digit; // stops growing past the last code point
      ++i;
    }
    if (i == digits_at) {
      return 0;
    }
    if (i < text.size() && text[i] == ';') {
      ++i;
    }
    if (value == 0 || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
      value = 0xFFFD;
    } else if (value >= 0x80 && value <= 0x9F) {
      value = kWindows1252High[value - 0x80];
    }
    AppendUtf8(out, value);
    return i - at;
  }
  constexpr size_t kLongestName = 8;
  size_t end = i;
  while (end < text.size() && end - i < kLongestName &&
         (IsAsciiAlpha(text[end]) || (end > i && text[end] >= '0' && text[end] <= '9'))) {
    ++end;
  }
  if (end < text.size() && text[end] == ';') {
    const std::string_view name = text.substr(i, end - i);
    for (const NamedReference& known : kNamedReferences) {
      if (known.name == name) {
        if (known.point != 0xAD) { // a soft hyphen shows nothing
          AppendUtf8(out, known.point);
        }
        return end + 1 - at;
      }
    }
    return 0;
  }
  for (const std::string_view legacy : kLegacyReferences) {
    if (text.substr(i, legacy.size()) == legacy) {
      for (const NamedReference& known : kNamedReferences) {
        if (known.name == legacy) {
          AppendUtf8(out, known.point);
          break;
        }
      }
      return 1 + legacy.size();
    }
  }
  return 0;
}

/** `text` with its character references decoded. */
std::string Decoded(const std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (size_t at = 0; at < text.size();) {
    if (text[at] == '&') {
      if (const size_t took = DecodeReference(text, at, out)) {
        at += took;
        continue;
      }
    }
    out.push_back(text[at]);
    ++at;
  }
  return out;
}

/** Where `</name` (any case, then a space, '/' or '>') starts at or after `from`; the end of `text` when nowhere. */
size_t FindEndTag(const std::string_view text, const size_t from, const std::string_view name) {
  for (size_t at = text.find("</", from); at != std::string_view::npos; at = text.find("</", at + 2)) {
    const size_t after = at + 2 + name.size();
    if (after > text.size()) {
      break;
    }
    bool same = true;
    for (size_t k = 0; k < name.size() && same; ++k) {
      same = Lower(text[at + 2 + k]) == name[k];
    }
    if (same && (after == text.size() || IsHtmlSpace(text[after]) || text[after] == '/' || text[after] == '>')) {
      return at;
    }
  }
  return text.size();
}

struct Open {
  Tag tag = Tag::Other;
  bool skipped = false;     ///< inside a dropped element: kept only so its end tag matches
  int next_number = 1;      ///< an ordered list's next item number
  bool ordered = false;     ///< a list: numbered
  bool marker_used = false; ///< an item: its marker went on its first block
  std::string marker;       ///< an item's marker
};

class HtmlReader {
public:
  std::vector<DocumentBlock> Read(const std::string_view text) {
    text_ = text;
    size_t at = 0;
    while (at < text_.size()) {
      const size_t lt = text_.find('<', at);
      const size_t text_end = lt == std::string_view::npos ? text_.size() : lt;
      if (text_end > at) {
        Text(Decoded(text_.substr(at, text_end - at)));
      }
      if (lt == std::string_view::npos) {
        break;
      }
      at = Markup(lt);
    }
    if (table_ > 0) {
      EndTable(); // a table never closed
    }
    Flush();
    return std::move(blocks_);
  }

private:
  /** The markup at `lt` ('<') read; where reading goes on. */
  size_t Markup(const size_t lt) {
    const std::string_view rest = text_.substr(lt);
    if (rest.substr(0, 4) == "<!--") {
      const size_t end = text_.find("-->", lt + 4);
      return end == std::string_view::npos ? text_.size() : end + 3;
    }
    if (rest.substr(0, 9) == "<![CDATA[") { // XHTML: its content is text
      const size_t end = text_.find("]]>", lt + 9);
      const size_t content_end = end == std::string_view::npos ? text_.size() : end;
      Text(std::string(text_.substr(lt + 9, content_end - lt - 9)));
      return end == std::string_view::npos ? text_.size() : end + 3;
    }
    if (rest.substr(0, 2) == "<!" || rest.substr(0, 2) == "<?" ||
        (rest.size() > 2 && rest.substr(0, 2) == "</" && !IsAsciiAlpha(rest[2]))) {
      const size_t end = text_.find('>', lt + 1); // a doctype, an XML declaration, a bogus comment
      return end == std::string_view::npos ? text_.size() : end + 1;
    }
    const bool closing = rest.substr(0, 2) == "</";
    size_t at = lt + (closing ? 2 : 1);
    if (at >= text_.size() || !IsAsciiAlpha(text_[at])) {
      Text("<"); // a lone '<' is text
      return lt + 1;
    }
    std::string name;
    while (at < text_.size() && !IsHtmlSpace(text_[at]) && text_[at] != '/' && text_[at] != '>') {
      if (name.size() < 16) { // longer than any name the reader knows
        name.push_back(Lower(text_[at]));
      }
      ++at;
    }
    const Tag tag = TagOf(name);
    if (tag == Tag::Svg && !closing && skip_ == 0 && table_ == 0 && pre_ == 0) {
      return Figure(lt);
    }
    Attributes attributes;
    at = ReadAttributes(at, tag, attributes);
    Spans(name == "span", closing);
    Marks(name, closing);
    if (closing) {
      EndTag(tag);
      return at;
    }
    StartTag(tag, attributes);
    if (attributes.self_closing && !IsVoid(tag)) {
      EndTag(tag); // XHTML's <p/>, <script/>
      return at;
    }
    if (IsRawText(tag)) {
      const size_t end = FindEndTag(text_, at, name);
      const size_t close = end == text_.size() ? end : text_.find('>', end);
      return close == std::string_view::npos ? text_.size() : close + 1;
    }
    return at;
  }

  /**
   * An inline `svg` at `lt`: a figure block when it is one (projects/in-app-reader IR010, SvgFigure.h), else left out
   * with its content as before (an icon leaves a space). Where reading goes on: after its end tag.
   */
  size_t Figure(const size_t lt) {
    const size_t end = SvgEnd(lt);
    std::optional<DocumentFigure> figure = ReadSvgFigure(text_.substr(lt, end - lt));
    if (!figure) {
      Space();
      return end;
    }
    Flush();
    DocumentBlock block;
    block.kind = DocumentBlock::Kind::Figure;
    block.text = FigureWords(*figure);
    block.figure = std::move(*figure);
    blocks_.push_back(std::move(block));
    return end;
  }

  /** After the '>' of the end tag of the `svg` at `lt` (an `svg` inside it counted), or the page's end. */
  size_t SvgEnd(const size_t lt) const {
    constexpr std::string_view kName = "svg";
    int depth = 0;
    for (size_t at = text_.find('<', lt); at != std::string_view::npos; at = text_.find('<', at + 1)) {
      const bool closing = at + 1 < text_.size() && text_[at + 1] == '/';
      const size_t name_at = at + (closing ? 2 : 1);
      const size_t after = name_at + kName.size();
      if (after >= text_.size()) {
        break;
      }
      bool same = true;
      for (size_t k = 0; k < kName.size() && same; ++k) {
        same = Lower(text_[name_at + k]) == kName[k];
      }
      if (!same || !(IsHtmlSpace(text_[after]) || text_[after] == '/' || text_[after] == '>')) {
        continue;
      }
      const size_t close = text_.find('>', after);
      if (close == std::string_view::npos) {
        break;
      }
      if (closing) {
        if (--depth <= 0) {
          return close + 1;
        }
      } else if (text_[close - 1] != '/') {
        ++depth;
      } else if (depth == 0) {
        return close + 1; // <svg/>
      }
    }
    return text_.size();
  }

  struct Attributes {
    std::string alt;
    std::string start;
    int colspan = 1;
    int rowspan = 1;
    bool self_closing = false;
  };

  /** The tag's attributes from `at` to its '>' (quotes honoured), keeping only what the reader uses; after the '>'. */
  size_t ReadAttributes(size_t at, const Tag tag, Attributes& attributes) {
    while (at < text_.size()) {
      const char c = text_[at];
      if (c == '>') {
        return at + 1;
      }
      if (c == '/' || IsHtmlSpace(c)) {
        attributes.self_closing = c == '/' && at + 1 < text_.size() && text_[at + 1] == '>';
        ++at;
        continue;
      }
      std::string name;
      while (at < text_.size() && !IsHtmlSpace(text_[at]) && text_[at] != '/' && text_[at] != '>' && text_[at] != '=') {
        if (name.size() < 8) {
          name.push_back(Lower(text_[at]));
        }
        ++at;
      }
      if (name.empty()) { // a stray '=' or the like
        ++at;
        continue;
      }
      while (at < text_.size() && IsHtmlSpace(text_[at])) {
        ++at;
      }
      if (at >= text_.size() || text_[at] != '=') {
        continue; // no value
      }
      ++at;
      while (at < text_.size() && IsHtmlSpace(text_[at])) {
        ++at;
      }
      size_t value_at = at;
      size_t value_end = at;
      if (at < text_.size() && (text_[at] == '"' || text_[at] == '\'')) {
        const size_t quote = text_.find(text_[at], at + 1);
        value_at = at + 1;
        value_end = quote == std::string_view::npos ? text_.size() : quote;
        at = quote == std::string_view::npos ? text_.size() : quote + 1;
      } else {
        while (at < text_.size() && !IsHtmlSpace(text_[at]) && text_[at] != '>') {
          ++at;
        }
        value_end = at;
      }
      if (tag == Tag::Img && name == "alt") {
        attributes.alt = Decoded(text_.substr(value_at, value_end - value_at));
      } else if (tag == Tag::Ol && name == "start") {
        attributes.start = std::string(text_.substr(value_at, std::min<size_t>(value_end - value_at, 12)));
      } else if ((tag == Tag::Td || tag == Tag::Th) && (name == "colspan" || name == "rowspan")) {
        const int span = ParseSpan(text_.substr(value_at, value_end - value_at));
        (name == "colspan" ? attributes.colspan : attributes.rowspan) = span;
      }
    }
    return text_.size();
  }

  void StartTag(const Tag tag, const Attributes& attributes) {
    if (tag == Tag::Other) {
      return;
    }
    if (tag == Tag::Body || (!IsHeadContent(tag) && head_open_ > 0)) {
      CloseHead(); // a page that never closed its head
    }
    if (skip_ > 0) {
      if (!IsVoid(tag) && !IsRawText(tag)) {
        Push(Open{tag});
      }
      return;
    }
    switch (tag) {
      case Tag::Br:
        if (table_ > 0) {
          Space();
        } else {
          LineBreak();
        }
        return;
      case Tag::Wbr:
      case Tag::Embed:
      case Tag::Input:
        return;
      case Tag::Img:
        if (!attributes.alt.empty()) {
          Text("[" + attributes.alt + "]");
        }
        return;
      case Tag::Hr:
        if (table_ > 0) {
          Space();
        } else {
          Flush();
          if (!blocks_.empty() && blocks_.back().kind != DocumentBlock::Kind::Rule) {
            blocks_.push_back({DocumentBlock::Kind::Rule, 0, {}, {}});
          }
        }
        return;
      default:
        break;
    }
    if (IsRawText(tag)) {
      return; // its content is dropped by Markup; nothing open
    }
    if (tag == Tag::Li && !lists_.empty() && open_[lists_.back()].tag == Tag::Li) {
      EndTag(Tag::Li); // a new item ends the one open, as in a browser
    }
    Breaks(tag);
    if ((tag == Tag::Td || tag == Tag::Th) && table_ == 1) {
      cell_open_ = true; // the cell before it was ended by Breaks
      cell_header_ = tag == Tag::Th;
      cell_colspan_ = attributes.colspan;
      cell_rowspan_ = attributes.rowspan;
    }
    if (tag == Tag::Caption && table_ == 1) {
      caption_open_ = true; // its text goes above the table, not into a row
    }
    Open open{tag};
    if (IsList(tag)) {
      open.ordered = tag == Tag::Ol;
      if (!attributes.start.empty()) {
        open.next_number = ParseStart(attributes.start);
      }
    } else if (tag == Tag::Li && table_ == 0) {
      open.marker = "•";
      if (!lists_.empty() && open_[lists_.back()].ordered) {
        Open& list = open_[lists_.back()];
        open.marker = std::to_string(list.next_number) + ".";
        list.next_number = std::min(list.next_number + 1, 999'999'999);
      }
    }
    Push(std::move(open));
  }

  void EndTag(const Tag tag) {
    if (tag == Tag::Other || IsVoid(tag) || IsRawText(tag) || open_count_[static_cast<size_t>(tag)] == 0) {
      if (tag == Tag::Br && skip_ == 0) { // </br> is a <br> to a browser
        StartTag(Tag::Br, {});
      }
      return;
    }
    if (skip_ == 0) {
      Breaks(tag);
    }
    while (!open_.empty()) { // every element popped was pushed once: linear over the page
      const Tag top = open_.back().tag;
      Pop();
      if (top == tag) {
        break;
      }
    }
  }

  /** What an element starting or ending at this point breaks: the paragraph, a cell, a row, the table. */
  void Breaks(const Tag tag) {
    if (skip_ > 0 || IsSkip(tag)) {
      if (skip_ == 0) {
        Space(); // a dropped element (an icon, a button) inside a paragraph leaves a space, not a break
      }
      return;
    }
    if (tag == Tag::Table) {
      if (table_ == 0) {
        Flush();
      } else {
        Space();
      }
      return;
    }
    if (table_ > 0) {
      if (table_ == 1 && (tag == Tag::Tr || tag == Tag::Caption)) {
        EndRow();
      } else if (table_ == 1 && (tag == Tag::Td || tag == Tag::Th)) {
        EndCell();
      } else {
        Space();
      }
      return;
    }
    Flush();
  }

  void Push(Open open) {
    if (open_.size() >= kHtmlMaxOpenElements) {
      return; // deeper tags are ignored; their text is kept where it is
    }
    const Tag tag = open.tag;
    ++open_count_[static_cast<size_t>(tag)];
    if (skip_ > 0) {
      open.skipped = true; // counted for its end tag only
      open_.push_back(std::move(open));
      return;
    }
    if (IsSkip(tag)) {
      ++skip_;
      head_open_ += tag == Tag::Head ? 1 : 0;
    } else if (IsPre(tag)) {
      ++pre_;
      pre_fresh_ = true;
    } else if (tag == Tag::Blockquote) {
      ++quote_;
    } else if (IsHeading(tag)) {
      ++heading_;
      heading_level_ = static_cast<int>(tag) - static_cast<int>(Tag::H1) + 1;
    } else if (tag == Tag::Table) {
      ++table_;
    } else if (IsList(tag) || tag == Tag::Li) {
      lists_.push_back(open_.size());
    }
    open_.push_back(std::move(open));
  }

  void Pop() {
    const Open& top = open_.back();
    const Tag tag = top.tag;
    const bool skipped = top.skipped;
    --open_count_[static_cast<size_t>(tag)];
    if (!skipped) {
      if (IsSkip(tag)) {
        --skip_;
        head_open_ -= tag == Tag::Head ? 1 : 0;
      } else if (IsPre(tag)) {
        --pre_;
      } else if (tag == Tag::Blockquote) {
        --quote_;
      } else if (IsHeading(tag)) {
        --heading_;
      } else if (tag == Tag::Table) {
        --table_;
      } else if (!lists_.empty() && lists_.back() == open_.size() - 1) {
        lists_.pop_back();
      }
    }
    open_.pop_back();
    if (!skipped && tag == Tag::Table && table_ == 0) {
      EndTable();
    }
  }

  void CloseHead() {
    while (head_open_ > 0 && !open_.empty()) {
      Pop();
    }
  }

  /** A cell's colspan or rowspan: its leading digits, 1 to kDocumentMaxCellSpan (1 when there are none). */
  static int ParseSpan(const std::string_view value) {
    int number = 0;
    size_t k = 0;
    while (k < value.size() && IsHtmlSpace(value[k])) {
      ++k;
    }
    for (; k < value.size() && value[k] >= '0' && value[k] <= '9'; ++k) {
      number = std::min(number * 10 + (value[k] - '0'), 1000);
    }
    return std::clamp(number, 1, kDocumentMaxCellSpan);
  }

  static int ParseStart(const std::string& value) {
    int number = 0;
    bool negative = false;
    size_t k = 0;
    if (!value.empty() && value[0] == '-') {
      negative = true;
      k = 1;
    }
    for (; k < value.size() && value[k] >= '0' && value[k] <= '9'; ++k) {
      number = number * 10 + (value[k] - '0');
      if (number > 99'999'999) { // a start no list reaches: stops before it overflows
        break;
      }
    }
    return negative ? -number : number;
  }

  /**
   * A heading's number label (`<h2><span class="no">1</span>Title</h2>`) is set apart by the page's style; with the
   * style gone, a space keeps it from the title. Only a span that starts the heading's text and is followed by text
   * outside a span counts (a heading made of spans is runs: no space). Sibling spans stay joined: rich-text exports
   * (word processors, saved articles) cut a sentence, even a word, into spans.
   */
  void Spans(const bool span, const bool closing) {
    if (!span || skip_ > 0 || pre_ > 0) {
      return;
    }
    if (!closing) {
      if (label_ended_) {
        label_ended_ = false; // a second span: the heading is runs of text, not a label and a title
        return;
      }
      label_span_ = heading_ > 0 && buffer_.empty();
    } else if (label_span_) {
      label_ended_ = true;
      label_span_ = false;
    }
  }

  /**
   * Bold (`b`, `strong`), italic (`i`, `em`) and code (`code`, `kbd`, `samp`, `tt`) as the text's styles. Each is a
   * count of open marks, at most kMaxMarkDepth (deeper ones keep their text); an end tag with none open is nothing.
   * They are not open elements: a mark left open runs on, as a browser carries it into the next paragraph.
   */
  void Marks(const std::string& name, const bool closing) {
    int* count = nullptr;
    if (name == "b" || name == "strong") {
      count = &bold_;
    } else if (name == "i" || name == "em") {
      count = &italic_;
    } else if (name == "code" || name == "kbd" || name == "samp" || name == "tt") {
      count = &code_;
    }
    if (!count || skip_ > 0) {
      return;
    }
    if (!closing) {
      *count = std::min(*count + 1, kMaxMarkDepth);
    } else if (*count > 0) {
      --*count;
    }
  }

  /** The style text gets here: none in preformatted text (a code block already). */
  uint8_t Style() const {
    if (pre_ > 0) {
      return 0;
    }
    return static_cast<uint8_t>((bold_ > 0 ? kDocumentBold : 0) | (italic_ > 0 ? kDocumentItalic : 0) |
                                (code_ > 0 ? kDocumentCode : 0));
  }

  void Append(const char c) {
    buffer_.push_back(c);
    buffer_styles_.push_back(Style());
  }

  // Text.

  void Text(const std::string& text) {
    if (skip_ > 0 || text.empty()) {
      return;
    }
    if (label_ended_ && text.find_first_not_of(" \t\n\r\f") != std::string::npos) {
      label_ended_ = false;
      Space(); // a heading's label before its title
    }
    if (pre_ > 0 && table_ == 0) {
      for (size_t k = 0; k < text.size(); ++k) {
        char c = text[k];
        if (c == '\r') {
          if (k + 1 < text.size() && text[k + 1] == '\n') {
            continue;
          }
          c = '\n';
        }
        if (pre_fresh_ && c == '\n') { // the line break right after <pre> is not content
          pre_fresh_ = false;
          continue;
        }
        pre_fresh_ = false;
        Append(c);
      }
      return;
    }
    for (const char c : text) {
      if (IsHtmlSpace(c)) {
        pending_space_ = true;
        continue;
      }
      if (pending_space_ && !buffer_.empty() && buffer_.back() != '\n') {
        // A space between styles is in what both sides share: "at <b>8 am</b> and" bolds no space.
        buffer_.push_back(' ');
        buffer_styles_.push_back(static_cast<uint8_t>(buffer_styles_.back() & Style()));
      }
      pending_space_ = false;
      Append(c);
    }
  }

  void Space() { pending_space_ = true; }

  void LineBreak() {
    if (pre_ > 0) {
      Append('\n');
      return;
    }
    if (!buffer_.empty()) {
      Append('\n');
    }
    pending_space_ = false;
  }

  /** A text taken from the buffer, with its styles. */
  struct Taken {
    std::string text;
    std::vector<DocumentStyleRun> styles;
  };

  /** The buffer's text: trimmed, at most one empty line in a row (code keeps its leading spaces); its styles kept. */
  Taken TakeBuffer(const bool code) {
    std::string text;
    std::vector<uint8_t> styles;
    text.swap(buffer_);
    styles.swap(buffer_styles_);
    pending_space_ = false;
    size_t begin = 0;
    while (begin < text.size() && (text[begin] == '\n' || (!code && IsHtmlSpace(text[begin])))) {
      ++begin;
    }
    size_t end = text.size();
    while (end > begin && IsHtmlSpace(text[end - 1])) {
      --end;
    }
    Taken out;
    out.text.reserve(end - begin);
    std::vector<uint8_t> kept;
    kept.reserve(end - begin);
    int newlines = 0;
    for (size_t k = begin; k < end; ++k) {
      if (text[k] == '\n') {
        ++newlines;
        if (newlines > 2) {
          continue;
        }
        if (!code) {
          while (!out.text.empty() && out.text.back() == ' ') {
            out.text.pop_back();
            kept.pop_back();
          }
        }
      } else {
        newlines = 0;
      }
      out.text.push_back(text[k]);
      kept.push_back(k < styles.size() ? styles[k] : 0);
    }
    for (size_t k = 0; k < kept.size(); ++k) {
      AppendStyleRun(out.styles, static_cast<uint32_t>(k), kept[k]);
    }
    return out;
  }

  /** The text so far as a block of the kind its place says. */
  void Flush() {
    label_span_ = false;
    label_ended_ = false;
    if (table_ > 0) {
      return; // a table's text goes into its cells
    }
    const bool code = pre_ > 0;
    Taken taken = TakeBuffer(code);
    if (taken.text.empty()) {
      return;
    }
    DocumentBlock block;
    block.text = std::move(taken.text);
    block.styles = std::move(taken.styles);
    if (code) {
      block.kind = DocumentBlock::Kind::Code;
    } else if (heading_ > 0) {
      for (char& c : block.text) {
        c = c == '\n' ? ' ' : c;
      }
      block.kind = DocumentBlock::Kind::Heading;
      block.level = std::min(heading_level_, 3);
    } else if (!lists_.empty() && open_[lists_.back()].tag == Tag::Li && !open_[lists_.back()].marker_used) {
      Open& item = open_[lists_.back()];
      item.marker_used = true; // an item's later paragraphs are plain ones
      block.kind = DocumentBlock::Kind::Item;
      block.marker = item.marker;
    } else if (quote_ > 0) {
      block.kind = DocumentBlock::Kind::Quote;
    } else {
      block.kind =
          block.text.find('\n') != std::string::npos ? DocumentBlock::Kind::Lines : DocumentBlock::Kind::Paragraph;
    }
    blocks_.push_back(std::move(block));
  }

  // Tables: their rows and cells (a Table block), and the same rows as text, cells split by " | ".

  void EndCell() {
    Taken cell = TakeBuffer(false);
    for (char& c : cell.text) {
      c = c == '\n' ? ' ' : c;
    }
    if (!cell.text.empty()) {
      cells_.push_back(cell.text);
    }
    if (cell_open_ || !cell.text.empty()) { // an empty cell keeps its place; stray text in a row is a cell of its own
      row_cells_.push_back({std::move(cell.text), std::move(cell.styles), cell_header_, cell_colspan_, cell_rowspan_});
    }
    cell_open_ = false;
    cell_header_ = false;
    cell_colspan_ = 1;
    cell_rowspan_ = 1;
  }

  void EndRow() {
    if (caption_open_) {
      caption_open_ = false;
      Taken caption = TakeBuffer(false);
      for (char& c : caption.text) {
        c = c == '\n' ? ' ' : c;
      }
      if (caption_.text.empty()) {
        caption_ = std::move(caption);
      }
      return;
    }
    EndCell();
    if (!row_cells_.empty()) {
      table_cells_ += row_cells_.size();
      if (table_cells_ > kDocumentMaxTableCells) {
        too_many_cells_ = true; // shown as text
        table_rows_.clear();
      } else if (!too_many_cells_) {
        table_rows_.push_back(std::move(row_cells_));
      }
      row_cells_.clear();
    }
    if (cells_.empty()) {
      return;
    }
    std::string row;
    for (const std::string& cell : cells_) {
      row += row.empty() ? "" : " | ";
      row += cell;
    }
    cells_.clear();
    rows_ += rows_.empty() ? "" : "\n";
    rows_ += row;
  }

  void EndTable() {
    EndRow();
    if (!caption_.text.empty()) {
      DocumentBlock block;
      block.text = std::move(caption_.text);
      block.styles = std::move(caption_.styles);
      blocks_.push_back(std::move(block));
    }
    caption_ = {};
    if (!rows_.empty()) {
      DocumentBlock block;
      block.kind = too_many_cells_ || table_rows_.empty() ? DocumentBlock::Kind::Code : DocumentBlock::Kind::Table;
      block.text = std::move(rows_);
      if (block.kind == DocumentBlock::Kind::Table) {
        block.rows = std::move(table_rows_);
      }
      blocks_.push_back(std::move(block));
    }
    rows_.clear();
    table_rows_.clear();
    table_cells_ = 0;
    too_many_cells_ = false;
  }

  std::string_view text_;
  std::vector<DocumentBlock> blocks_;
  std::vector<Open> open_;
  std::vector<size_t> lists_; ///< where the open lists and items are in open_, innermost last
  std::array<size_t, static_cast<size_t>(Tag::Count)> open_count_{};
  int skip_ = 0;
  int head_open_ = 0;
  int pre_ = 0;
  bool pre_fresh_ = false;
  int quote_ = 0;
  int heading_ = 0;
  int heading_level_ = 1;
  int table_ = 0;
  std::string buffer_;
  std::vector<uint8_t> buffer_styles_; ///< each byte of buffer_'s style
  bool caption_open_ = false;          ///< the table's caption is being read
  Taken caption_;                      ///< a table's caption: a paragraph above it
  int bold_ = 0;
  int italic_ = 0;
  int code_ = 0;
  bool pending_space_ = false;
  bool label_span_ = false;  ///< the open span started a heading's text
  bool label_ended_ = false; ///< that span ended; the heading's text that follows gets a space before it
  std::vector<std::string> cells_;
  std::string rows_;
  std::vector<DocumentCell> row_cells_;
  std::vector<std::vector<DocumentCell>> table_rows_;
  size_t table_cells_ = 0;
  bool too_many_cells_ = false;
  bool cell_open_ = false;
  bool cell_header_ = false;
  int cell_colspan_ = 1;
  int cell_rowspan_ = 1;
};

} // namespace

std::vector<DocumentBlock> HtmlBlocks(const std::string_view text) {
  return HtmlReader().Read(text);
}

std::string HtmlDecoded(const std::string_view text) {
  return Decoded(text);
}

bool HtmlHasScript(const std::string_view text) {
  constexpr std::string_view kScript = "<script";
  for (size_t at = text.find('<'); at != std::string_view::npos; at = text.find('<', at + 1)) {
    if (text.size() - at < kScript.size()) {
      return false;
    }
    bool same = true;
    for (size_t k = 1; k < kScript.size() && same; ++k) {
      same = Lower(text[at + k]) == kScript[k];
    }
    const size_t after = at + kScript.size();
    if (same && (after == text.size() || IsHtmlSpace(text[after]) || text[after] == '>' || text[after] == '/')) {
      return true;
    }
  }
  return false;
}

} // namespace pp::dude::present
