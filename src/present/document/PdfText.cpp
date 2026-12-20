#include "present/document/PdfText.h"

#include "present/document/CjkRadicals.h"
#include "present/document/PdfFonts.h"
#include "present/document/PdfObjects.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

constexpr size_t kMaxPages = 100000;
constexpr int kMaxTreeDepth = 64;
constexpr int kMaxFormDepth = 8;
constexpr size_t kMaxOperands = 16;
constexpr size_t kMaxContentArray = 4096;       // a TJ array's parts kept
constexpr size_t kMaxContentBytes = 256u << 20; // content read over the whole file (forms drawn again count again)
constexpr size_t kMaxContentValues = 64u << 20; // operands and operators read over the whole file
constexpr size_t kMaxTextBytes = 32u << 20;     // text written over the whole file
constexpr size_t kMaxGlyphsPerString = 1u << 16;
constexpr size_t kMaxFormDraws = 1u << 16;    // forms drawn over the whole file (a form drawing a form 3000 times)
constexpr size_t kMaxFonts = 1024;            // fonts built over the whole file
constexpr size_t kMaxValueBytes = 128u << 20; // the memory the file's values may take, estimated
constexpr size_t kMaxFontEntries = 1u << 20;  // CMap and width entries over all fonts

/** A string's bytes with no font to read them by: UTF-16BE after its byte order mark, else one byte a character. */
std::string PlainString(const std::string& bytes) {
  if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFE &&
      static_cast<unsigned char>(bytes[1]) == 0xFF) {
    std::u16string units;
    for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
      units +=
          static_cast<char16_t>((static_cast<unsigned char>(bytes[i]) << 8) | static_cast<unsigned char>(bytes[i + 1]));
    }
    return PdfUtf16ToUtf8(units);
  }
  if (bytes.find('\0') != std::string::npos) {
    return {}; // a font's own two-byte codes: nothing to read them with
  }
  std::string out;
  for (const char c : bytes) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x20 || byte == '\t') {
      PdfAppendUtf8(out, byte);
    }
  }
  return out;
}

/** The text's lines trimmed, runs of blank lines as one. */
std::string Tidy(const std::string& text) {
  std::string out;
  size_t start = 0;
  bool blank = false;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string_view line(text.data() + start, end - start);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) {
      line.remove_suffix(1);
    }
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
      line.remove_prefix(1);
    }
    if (line.empty()) {
      blank = !out.empty();
    } else {
      if (!out.empty()) {
        out += blank ? "\n\n" : "\n";
      }
      out += line;
      blank = false;
    }
    if (end == text.size()) {
      break;
    }
    start = end + 1;
  }
  return out;
}

struct Matrix {
  double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;

  /** `this` after `m` (m × this). */
  Matrix After(const Matrix& m) const {
    return {m.a * a + m.b * c, m.a * b + m.b * d,     m.c * a + m.d * c,
            m.c * b + m.d * d, m.e * a + m.f * c + e, m.e * b + m.f * d + f};
  }
};

/** What reading the whole file may still spend (shared by every page and form). */
struct Spend {
  PdfBudget content = [] {
    PdfBudget budget;
    budget.decoded_bytes = SIZE_MAX; // content streams are decoded through the document's budget
    budget.values = kMaxContentValues;
    return budget;
  }();
  size_t content_bytes = kMaxContentBytes;
  size_t text_bytes = kMaxTextBytes;
  size_t form_draws = kMaxFormDraws;
  size_t fonts = kMaxFonts;
};

/** A resources dictionary's fonts and forms, looked up by name once each. */
struct Scope {
  PdfObject fonts;
  PdfObject xobjects;
  std::unordered_map<std::string, const PdfFont*> font_by_name;
};

class TextReader {
public:
  TextReader(PdfDocument& document, Spend& spend) : document_(document), spend_(spend) {}

  /** A page's (or a stream's) content: its text, lines as the text moves. */
  std::string Read(const std::vector<std::shared_ptr<const PdfStreamBytes>>& contents, const PdfObject& resources) {
    text_.clear();
    has_end_ = false;
    Scope scope = ScopeOf(resources);
    for (const std::shared_ptr<const PdfStreamBytes>& content : contents) {
      Interpret(content->View(), scope, 0);
    }
    return Tidy(text_);
  }

private:
  Scope ScopeOf(const PdfObject& resources) {
    const PdfObject dictionary = document_.Resolve(resources);
    Scope scope;
    scope.fonts = document_.Resolve(dictionary.Get("Font"));
    scope.xobjects = document_.Resolve(dictionary.Get("XObject"));
    return scope;
  }

  const PdfFont* FontNamed(Scope& scope, const std::string& name) {
    if (const auto found = scope.font_by_name.find(name); found != scope.font_by_name.end()) {
      return found->second;
    }
    const PdfFont* font = nullptr;
    const PdfObject& entry = scope.fonts.Get(name);
    if (entry.Is(PdfObject::Type::Ref)) {
      const auto kept = fonts_by_object_.find(entry.ref_number);
      font = kept != fonts_by_object_.end() ? kept->second.get()
                                            : (fonts_by_object_[entry.ref_number] = Build(entry)).get();
    } else if (entry.IsDict() && entry.items) {
      // A font written into its resources: kept by its dictionary (held here, so no other takes its address), so a
      // form drawn again and again builds it once.
      const auto kept = direct_fonts_.find(entry.items.get());
      if (kept != direct_fonts_.end()) {
        font = kept->second.second.get();
      } else {
        auto& slot = direct_fonts_[entry.items.get()];
        slot.first = entry.items;
        slot.second = Build(entry);
        font = slot.second.get();
      }
    }
    scope.font_by_name[name] = font;
    return font;
  }

  /** A font built, while the file may still build one (none past kMaxFonts: its strings read as plain bytes). */
  std::unique_ptr<PdfFont> Build(const PdfObject& entry) {
    if (spend_.fonts == 0) {
      return nullptr;
    }
    --spend_.fonts;
    return std::make_unique<PdfFont>(PdfFont::Load(document_, entry));
  }

  void Interpret(const std::string_view content, Scope& scope, const int depth) {
    if (content.size() > spend_.content_bytes) {
      return;
    }
    spend_.content_bytes -= content.size();
    // Operands keep one level: a TJ array's strings and numbers; an array in an array is read past.
    PdfLexer lexer(content, spend_.content, kMaxContentArray, /*kept_depth=*/1);
    std::vector<PdfObject> operands;
    while (!lexer.AtEnd() && spend_.text_bytes > 0) {
      std::string keyword;
      PdfObject operand = lexer.Next(&keyword, false);
      if (keyword.empty()) {
        if (operands.size() == kMaxOperands) {
          operands.erase(operands.begin());
        }
        operands.push_back(std::move(operand));
        continue;
      }
      (void)lexer.Keyword();
      if (keyword == "BI") {
        SkipInlineImage(lexer, content);
      } else if (keyword == "Do") {
        if (!operands.empty() && operands.back().Is(PdfObject::Type::Name) && depth < kMaxFormDepth) {
          DrawForm(scope, operands.back().text, depth);
        }
      } else {
        Operator(keyword, operands, scope);
      }
      operands.clear();
    }
  }

  void SkipInlineImage(PdfLexer& lexer, const std::string_view content) {
    // The image's dictionary up to ID, then its bytes up to an EI between spaces.
    while (!lexer.AtEnd()) {
      std::string keyword;
      (void)lexer.Next(&keyword, false);
      if (!keyword.empty()) {
        (void)lexer.Keyword();
        if (keyword == "ID") {
          break;
        }
      }
    }
    size_t at = lexer.Pos() + 1;
    while (true) {
      at = content.find("EI", at);
      if (at == std::string_view::npos) {
        lexer.Seek(content.size());
        return;
      }
      const bool before = at > 0 && (content[at - 1] == ' ' || content[at - 1] == '\n' || content[at - 1] == '\r' ||
                                     content[at - 1] == '\t');
      const bool after = at + 2 >= content.size() || content[at + 2] == ' ' || content[at + 2] == '\n' ||
                         content[at + 2] == '\r' || content[at + 2] == '\t';
      if (before && after) {
        lexer.Seek(at + 2);
        return;
      }
      at += 2;
    }
  }

  void DrawForm(Scope& scope, const std::string& name, const int depth) {
    const PdfObject& named = scope.xobjects.Get(name);
    if (!named.Is(PdfObject::Type::Ref) || spend_.form_draws == 0) {
      return; // a stream is always an object of its own
    }
    --spend_.form_draws;
    const PdfObject form = document_.Resolve(named);
    if (!form.Is(PdfObject::Type::Stream) || !form.Get("Subtype").IsName("Form")) {
      return;
    }
    // Decoded once per form, however often it is drawn (PdfDocument::StreamData keeps it).
    const std::shared_ptr<const PdfStreamBytes> data = document_.StreamData(form);
    if (!data) {
      return;
    }
    const PdfObject& resources = form.Get("Resources");
    Scope inner = resources.type == PdfObject::Type::Null ? Scope{scope.fonts, scope.xobjects, {}} : ScopeOf(resources);
    const State saved = state_;
    state_ = State{};
    force_line_ = true; // a form is a block of its own (a header, a stamp, a box): its text starts a line
    Interpret(data->View(), inner, depth + 1);
    state_ = saved;
    force_line_ = true;
  }

  static double Number(const std::vector<PdfObject>& operands, const size_t from_end) {
    if (operands.size() < from_end) {
      return 0;
    }
    const PdfObject& operand = operands[operands.size() - from_end];
    return operand.Is(PdfObject::Type::Number) ? operand.number : 0;
  }

  void Operator(const std::string& op, const std::vector<PdfObject>& operands, Scope& scope) {
    if (op == "BT") {
      state_.line = Matrix{};
      state_.text = Matrix{};
    } else if (op == "Tf") {
      if (operands.size() >= 2 && operands[operands.size() - 2].Is(PdfObject::Type::Name)) {
        state_.font = FontNamed(scope, operands[operands.size() - 2].text);
      }
      state_.size = Number(operands, 1);
    } else if (op == "Tc") {
      state_.char_spacing = Number(operands, 1);
    } else if (op == "Tw") {
      state_.word_spacing = Number(operands, 1);
    } else if (op == "Tz") {
      state_.scale = Number(operands, 1) / 100.0;
    } else if (op == "TL") {
      state_.leading = Number(operands, 1);
    } else if (op == "Td") {
      MoveLine(Number(operands, 2), Number(operands, 1));
    } else if (op == "TD") {
      state_.leading = -Number(operands, 1);
      MoveLine(Number(operands, 2), Number(operands, 1));
    } else if (op == "Tm" && operands.size() >= 6) {
      state_.line = {Number(operands, 6), Number(operands, 5), Number(operands, 4),
                     Number(operands, 3), Number(operands, 2), Number(operands, 1)};
      state_.text = state_.line;
    } else if (op == "T*") {
      NextLine();
    } else if (op == "Tj") {
      if (!operands.empty() && operands.back().Is(PdfObject::Type::String)) {
        Show(operands.back().text);
      }
    } else if (op == "'") {
      NextLine();
      if (!operands.empty() && operands.back().Is(PdfObject::Type::String)) {
        Show(operands.back().text);
      }
    } else if (op == "\"") {
      state_.word_spacing = Number(operands, 3);
      state_.char_spacing = Number(operands, 2);
      NextLine();
      if (!operands.empty() && operands.back().Is(PdfObject::Type::String)) {
        Show(operands.back().text);
      }
    } else if (op == "TJ") {
      if (operands.empty()) {
        return;
      }
      for (const PdfObject& part : operands.back().Array()) {
        if (part.Is(PdfObject::Type::String)) {
          Show(part.text);
        } else if (part.Is(PdfObject::Type::Number)) {
          Advance(-part.number / 1000.0 * state_.size * state_.scale);
        }
      }
    }
  }

  void MoveLine(const double tx, const double ty) {
    state_.line = state_.line.After(Matrix{1, 0, 0, 1, tx, ty});
    state_.text = state_.line;
  }

  void NextLine() {
    MoveLine(0, -state_.leading);
    force_line_ = true;
  }

  void Advance(const double tx) {
    state_.text.e += tx * state_.text.a;
    state_.text.f += tx * state_.text.b;
  }

  /** Where the next glyph goes against where the last one ended: a line break or a space before it. */
  void Place() {
    const double em = std::abs(state_.size) * std::hypot(state_.text.c, state_.text.d);
    const double x = state_.text.e;
    const double y = state_.text.f;
    if (has_end_) {
      // Along the text's direction (rotated text keeps its lines).
      const double length = std::hypot(state_.text.a, state_.text.b);
      const double ux = length > 0 ? state_.text.a / length : 1;
      const double uy = length > 0 ? state_.text.b / length : 0;
      const double along = (x - end_x_) * ux + (y - end_y_) * uy;
      const double across = -(x - end_x_) * uy + (y - end_y_) * ux;
      if (force_line_ || std::abs(across) > std::max(0.5 * em, 1e-6)) {
        Write("\n");
        if (across < -1.8 * std::max(em, end_em_)) {
          Write("\n"); // a gap of more than a line: a new paragraph
        }
      } else if (along > std::max(0.15 * em, 0.0) && along > 0 && !text_.empty() && text_.back() != ' ' &&
                 text_.back() != '\n') {
        Write(" ");
      }
    } else if (force_line_) {
      Write("\n");
    }
    force_line_ = false;
  }

  void Show(const std::string& bytes) {
    Place();
    const double size = state_.size;
    if (state_.font == nullptr) {
      Write(PlainString(bytes));
      for (const char c : bytes) {
        Advance(((0.5 * size) + state_.char_spacing + (c == ' ' ? state_.word_spacing : 0)) * state_.scale);
      }
    } else {
      glyphs_.clear();
      state_.font->Read(bytes, glyphs_, kMaxGlyphsPerString);
      for (const PdfFont::Glyph& glyph : glyphs_) {
        Write(glyph.text);
        Advance(((glyph.width * size) + state_.char_spacing + (glyph.space ? state_.word_spacing : 0)) * state_.scale);
      }
    }
    end_x_ = state_.text.e;
    end_y_ = state_.text.f;
    end_em_ = std::abs(size) * std::hypot(state_.text.c, state_.text.d);
    has_end_ = true;
  }

  void Write(const std::string& text) {
    const size_t take = std::min(text.size(), spend_.text_bytes);
    text_.append(text, 0, take);
    spend_.text_bytes -= take;
  }

  struct State {
    Matrix line;
    Matrix text;
    const PdfFont* font = nullptr;
    double size = 0;
    double char_spacing = 0;
    double word_spacing = 0;
    double scale = 1;
    double leading = 0;
  };

  PdfDocument& document_;
  Spend& spend_;
  State state_;
  std::string text_;
  bool has_end_ = false;
  bool force_line_ = false;
  double end_x_ = 0;
  double end_y_ = 0;
  double end_em_ = 0;
  std::vector<PdfFont::Glyph> glyphs_;
  std::unordered_map<uint32_t, std::unique_ptr<PdfFont>> fonts_by_object_;
  std::unordered_map<const PdfContainer*, std::pair<std::shared_ptr<const PdfContainer>, std::unique_ptr<PdfFont>>>
      direct_fonts_;
};

struct Page {
  PdfObject page;
  PdfObject resources;
};

/** The page tree's leaves in order, each with the resources it has or inherits. */
std::vector<Page> PagesOf(PdfDocument& document) {
  std::vector<Page> pages;
  const PdfObject root = document.Resolve(document.Trailer().Get("Root"));
  struct Node {
    PdfObject object;
    PdfObject resources;
    int depth;
  };
  std::vector<Node> stack;
  std::unordered_set<uint32_t> seen;
  const PdfObject& top = root.Get("Pages");
  if (top.Is(PdfObject::Type::Ref)) {
    seen.insert(top.ref_number);
  }
  stack.push_back({document.Resolve(top), {}, 0});
  while (!stack.empty() && pages.size() < kMaxPages) {
    Node node = std::move(stack.back());
    stack.pop_back();
    if (!node.object.IsDict()) {
      continue;
    }
    const PdfObject& own = node.object.Get("Resources");
    PdfObject resources = own.type == PdfObject::Type::Null ? node.resources : own;
    const PdfObject kids = document.Resolve(node.object.Get("Kids"));
    if (kids.Is(PdfObject::Type::Array) && !node.object.Get("Type").IsName("Page")) {
      if (node.depth >= kMaxTreeDepth) {
        continue;
      }
      const std::vector<PdfObject>& items = kids.Array();
      for (auto kid = items.rbegin(); kid != items.rend(); ++kid) { // reversed: the first kid is read first
        if (kid->Is(PdfObject::Type::Ref) && !seen.insert(kid->ref_number).second) {
          continue; // a page or node reached twice (a loop)
        }
        stack.push_back({document.Resolve(*kid), resources, node.depth + 1});
      }
      continue;
    }
    pages.push_back({std::move(node.object), std::move(resources)});
  }
  return pages;
}

/** The document's language (the catalog's /Lang) as the forms its Han characters take. */
HanRegion RegionOf(PdfDocument& document) {
  const PdfObject root = document.Resolve(document.Trailer().Get("Root"));
  const PdfObject lang = document.Resolve(root.Get("Lang"));
  return lang.Is(PdfObject::Type::String) ? HanRegionOfLanguage(PlainString(lang.text.str())) : HanRegion::Unicode;
}

/** A page's text as read, its CJK radicals as the ideographs they were drawn as (WithUnifiedIdeographs). */
void AddPage(std::vector<DocumentBlock>& blocks, const std::string& text, const HanRegion region) {
  if (text.empty()) {
    return;
  }
  if (!blocks.empty()) {
    blocks.push_back({DocumentBlock::Kind::Rule, 0, {}, {}});
  }
  blocks.push_back({DocumentBlock::Kind::Lines, 0, {}, WithUnifiedIdeographs(text, region)});
}

} // namespace

PdfText PdfReadText(const std::string_view bytes) {
  PdfText read;
  if (bytes.substr(0, 1024).find("%PDF-") == std::string_view::npos) {
    return read;
  }
  PdfBudget budget;
  budget.decoded_bytes = kPdfMaxInflatedBytes;
  // The file read a few times over (the cross-references, a scan, a stream found again); what its filters decode adds
  // to it as they do (PdfDocument::StreamData).
  budget.lexed_bytes = 4 * bytes.size();
  budget.value_bytes = kMaxValueBytes;
  budget.font_entries = kMaxFontEntries;
  PdfDocument document(bytes, budget);
  if (document.Encrypted()) {
    read.encrypted = true;
    return read;
  }
  Spend spend;
  TextReader reader(document, spend);
  const HanRegion region = RegionOf(document);
  const std::vector<Page> pages = PagesOf(document);
  for (const Page& page : pages) {
    // Each part is decoded once (PdfDocument::StreamData keeps it), so a part listed 200000 times is shared, and
    // reading it again is charged as the lexer walks it.
    std::vector<std::shared_ptr<const PdfStreamBytes>> contents;
    const PdfObject content = document.Resolve(page.page.Get("Contents"));
    if (content.Is(PdfObject::Type::Stream)) {
      if (std::shared_ptr<const PdfStreamBytes> data = document.StreamData(content)) {
        contents.push_back(std::move(data));
      }
    } else {
      for (const PdfObject& part : content.Array()) {
        if (std::shared_ptr<const PdfStreamBytes> data = document.StreamData(document.Resolve(part))) {
          contents.push_back(std::move(data));
        }
      }
    }
    AddPage(read.blocks, reader.Read(contents, page.resources), region);
  }
  if (pages.empty()) {
    // No page tree: every stream that draws text, in file order, as a page of its own.
    for (const PdfObject& stream : document.StreamsInFileOrder()) {
      std::shared_ptr<const PdfStreamBytes> data = document.StreamData(stream);
      if (!data || data->View().find("BT") == std::string_view::npos) {
        continue;
      }
      std::vector<std::shared_ptr<const PdfStreamBytes>> contents;
      contents.push_back(std::move(data));
      AddPage(read.blocks, reader.Read(contents, PdfObject{}), region);
    }
  }
  return read;
}

std::vector<DocumentBlock> PdfBlocks(const std::string_view bytes) {
  return PdfReadText(bytes).blocks;
}

} // namespace pp::dude::present
