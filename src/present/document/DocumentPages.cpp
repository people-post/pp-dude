#include "present/document/DocumentPages.h"

#include "platform/IAssetLocator.h"
#include "present/document/DocumentBlocks.h"
#include "view/ViewSystem.h"
#include "view/shell/FontFaces.h"

#include <lunasvg.h>

#include <string>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

const char* KindName(const DocumentBlock& block) {
  switch (block.kind) {
    case DocumentBlock::Kind::Heading:
      return block.level <= 1 ? "h1" : block.level == 2 ? "h2" : "h3";
    case DocumentBlock::Kind::Paragraph:
      return "p";
    case DocumentBlock::Kind::Lines:
      return "lines";
    case DocumentBlock::Kind::Item:
      return "item";
    case DocumentBlock::Kind::Quote:
      return "quote";
    case DocumentBlock::Kind::Code:
      return "code";
    case DocumentBlock::Kind::Rule:
      return "rule";
    case DocumentBlock::Kind::Table:
      return "table";
    case DocumentBlock::Kind::Figure:
      return "figure";
  }
  return "p";
}

static_assert(kDocumentBold == view::kTextBold && kDocumentItalic == view::kTextItalic &&
              kDocumentCode == view::kTextCode);
static_assert(kDocumentCellBytes == view::kTableCellBytes);

std::vector<view::StyleRun> StyleRunsOf(const std::vector<DocumentStyleRun>& runs) {
  std::vector<view::StyleRun> out;
  out.reserve(runs.size());
  for (const DocumentStyleRun& run : runs) {
    out.push_back({run.begin, run.style});
  }
  return out;
}

view::Figure FigureOf(const DocumentFigure& figure) {
  view::Figure out{figure.view_box, figure.preserve_aspect_ratio, figure.width, figure.height, {}};
  out.nodes.reserve(figure.nodes.size());
  for (const DocumentFigureNode& node : figure.nodes) {
    out.nodes.push_back({node.name, node.depth, node.attributes, node.text});
  }
  return out;
}

/**
 * Gives the figure renderer (lunasvg) the font file at `path` as `family`, from the bytes the app's own engine holds
 * (view::FontFileBytes, kept for the process). False when the file could not be read or the face was refused.
 */
bool LoadFigureFace(const std::string& path, const char* family, const bool bold) {
  const auto& bytes = view::FontFileBytes(path);
  return !bytes.empty() && lunasvg_add_font_face_from_data(family, bold, false /*italic*/, bytes.data(), bytes.size(),
                                                           nullptr /*destroy*/, nullptr /*closure*/);
}

/** The app's fonts given to the figure renderer, once, before the first figure is drawn. */
void LoadFigureFonts() {
  static bool loaded = false;
  if (loaded) {
    return;
  }
  loaded = true;
  const auto path = [](const char* relative) { return platform::IAssetLocator::Instance().Resolve(relative); };
  LoadFigureFace(path("fonts/Inter-Regular.ttf"), view::kFigureFamily, false);
  LoadFigureFace(path("fonts/Inter-Bold.ttf"), view::kFigureFamily, true);
  LoadFigureFace(path("fonts/NotoSansSC-Medium.otf"), view::kFigureCjkFamily, false);
  LoadFigureFace(path("fonts/NotoSansSC-Bold.otf"), view::kFigureCjkFamily, true);
}

view::DocumentModel::Row RowOf(const DocumentBlock& block) {
  view::DocumentModel::Row row{KindName(block), block.marker.c_str(), block.text.c_str()};
  row.styles = StyleRunsOf(block.styles);
  row.table.reserve(block.rows.size());
  for (const std::vector<DocumentCell>& cells : block.rows) {
    std::vector<view::TableCell>& out = row.table.emplace_back();
    out.reserve(cells.size());
    for (const DocumentCell& cell : cells) {
      out.push_back({cell.text, StyleRunsOf(cell.styles), cell.header, cell.colspan, cell.rowspan});
    }
  }
  if (block.kind == DocumentBlock::Kind::Figure) {
    row.figure = FigureOf(block.figure);
  }
  return row;
}

} // namespace

DocumentPages::DocumentPages() {
  model_.SetOnOpenElsewhere([this]() { OpenElsewhere(); });
}

int DocumentPages::Open(const Document& document) {
  return OpenRead(ReadDocumentOf(document.title, document.format, document.bytes));
}

int DocumentPages::OpenRead(ReadDocument document) {
  if (!shell_.push_page) {
    return 0;
  }
  Show(document); // the page must have its text before the shell plays its push
  view::PaneSpec spec;
  spec.key = kKey;
  const int page_id = shell_.push_page(spec);
  if (page_id != 0) {
    pages_[page_id] = std::move(document);
  }
  return page_id;
}

void DocumentPages::DropAttachmentPages() {
  std::vector<int> drop;
  for (const auto& [page_id, page] : pages_) {
    if (page.source) {
      drop.push_back(page_id);
    }
  }
  for (const int page_id : drop) {
    if (shell_.close_transient && (!shell_.has_transient || shell_.has_transient(page_id))) {
      shell_.close_transient(page_id); // its popped notice forgets it too
    }
    pages_.erase(page_id);
  }
  if (shown_source_) {
    shown_source_.reset();
    model_.Show({}, ui::String());
  }
}

void DocumentPages::OnPageShown(const int page_id) {
  const auto page = pages_.find(page_id);
  if (page != pages_.end()) {
    Show(page->second);
  }
}

void DocumentPages::OnPagePopped(const int page_id) {
  pages_.erase(page_id);
}

std::string DocumentPages::PageTitle(const int page_id) const {
  const auto page = pages_.find(page_id);
  return page != pages_.end() ? page->second.title : std::string();
}

void DocumentPages::Show(const ReadDocument& document) {
  std::vector<view::DocumentModel::Row> rows;
  rows.reserve(document.blocks.size());
  for (const DocumentBlock& block : document.blocks) {
    if (block.kind == DocumentBlock::Kind::Figure) {
      LoadFigureFonts();
    }
    rows.push_back(RowOf(block));
  }
  shown_source_ = document.source;
  const std::string note = document.note_key.empty() ? std::string() : view::ViewText(document.note_key);
  // Only an attachment's page says it is a simple view: its "Open in another app" is the other choice.
  const std::string lead =
      document.source && document.simple_view ? view::ViewText(kDocumentSimpleViewLead) : std::string();
  model_.Show(std::move(rows), note.c_str(), document.source.has_value(), lead.c_str());
}

void DocumentPages::OpenElsewhere() {
  if (shown_source_ && open_elsewhere_) {
    open_elsewhere_(*shown_source_);
  }
}

} // namespace pp::dude::present
