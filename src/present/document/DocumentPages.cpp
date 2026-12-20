#include "present/document/DocumentPages.h"

#include "present/document/DocumentBlocks.h"
#include "view/ViewSystem.h"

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
  }
  return "p";
}

} // namespace

int DocumentPages::Open(Document document) {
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

void DocumentPages::Show(const Document& document) {
  const std::vector<DocumentBlock> blocks = DocumentBlocksOf(document.format, document.bytes);
  std::vector<view::DocumentModel::Row> rows;
  rows.reserve(blocks.size());
  for (const DocumentBlock& block : blocks) {
    rows.push_back({KindName(block), block.marker.c_str(), block.text.c_str()});
  }
  const char* note =
      document.format == DocumentFormat::Pdf && !document.bytes.empty() ? "document.pdf_no_text" : "document.empty";
  model_.Show(std::move(rows), view::ViewText(note).c_str());
}

} // namespace pp::dude::present
