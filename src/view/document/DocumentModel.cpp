#include "view/document/DocumentModel.h"

#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Element.h>
#include <ui/dom/Event.h>
#include <ui/layout/Box.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>

namespace pp::dude::view {

namespace {

constexpr const char* kModel = "document";
constexpr const char* kSpaceClass = "document-space";
constexpr const char* kBlockClass = "document-block";

ui::String Pixels(const float value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.2fpx", static_cast<double>(value));
  return text;
}

} // namespace

bool DocumentModel::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) { Bind(ctor); });
}

void DocumentModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("kind", &Row::kind);
    row.RegisterMember("marker", &Row::marker);
    row.RegisterMember("text", &Row::text);
    row.RegisterMember("body_rml", &Row::body_rml);
  }
  ctor.RegisterArray<std::vector<Row>>();
  ctor.Bind("document_blocks", &rows_);
  ctor.Bind("document_note", &note_);
  ctor.Bind("document_lead", &lead_);
  ctor.Bind("document_open_elsewhere", &open_elsewhere_);
  ctor.Bind("document_top_space", &top_space_);
  ctor.BindEventCallback("document_scroll", [this](ui::DataModelHandle, ui::Event& event, const ui::VariantList&) {
    OnScroll(event.GetCurrentElement());
  });
  ctor.BindEventCallback("document_open_elsewhere", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
    if (on_open_elsewhere_) {
      on_open_elsewhere_();
    }
  });
}

void DocumentModel::Show(std::vector<Row> rows, ui::String note, const bool open_elsewhere, ui::String lead) {
  if (rows.empty() || rows != all_rows_) {
    all_rows_ = std::move(rows);
    std::vector<size_t> sizes;
    sizes.reserve(all_rows_.size());
    for (const Row& row : all_rows_) {
      size_t cells = 0;
      for (const std::vector<TableCell>& cells_of_row : row.table) {
        cells += cells_of_row.size();
      }
      // An empty cell is laid out too; a figure is a chunk of its own (its texture is the page's largest thing).
      sizes.push_back(row.figure.nodes.empty() ? row.marker.size() + row.text.size() + cells * kTableCellBytes
                                               : kDocumentChunkBytes);
    }
    window_.Reset(sizes);
  }
  note_ = all_rows_.empty() ? std::move(note) : ui::String();
  lead_ = all_rows_.empty() ? ui::String() : std::move(lead);
  open_elsewhere_ = open_elsewhere;
  ApplyWindow();
  DataModelHost& host = DataModelHost::Instance();
  host.Dirty(kModel, "document_note");
  host.Dirty(kModel, "document_lead");
  host.Dirty(kModel, "document_open_elsewhere");
}

bool DocumentModel::Scrolled(const float scroll_top, const float scroll_height, const float client_height,
                             const std::function<std::optional<float>(size_t block)>& space_before) {
  if (client_height <= 0.5f) {
    return false; // not laid out
  }
  const float max_top = std::max(0.f, scroll_height - client_height);
  // A viewport ahead: the next chunk is drawn before the reader gets to the end of what is.
  const bool near_bottom = max_top - scroll_top <= client_height;
  const bool near_top = scroll_top - window_.TopSpace() <= client_height;
  bool moved = false;
  if (near_bottom && window_.MoreBelow()) {
    moved = window_.GrowDown(space_before);
  } else if (near_top && window_.MoreAbove()) {
    moved = window_.GrowUp();
  }
  if (moved) {
    ApplyWindow();
  }
  return moved;
}

void DocumentModel::OnScroll(ui::Element* page) {
  if (!page) {
    return;
  }
  ui::Element* space = nullptr;
  std::vector<ui::Element*> blocks;
  for (int i = 0; i < page->GetNumChildren(); ++i) {
    ui::Element* child = page->GetChild(i);
    if (child->IsClassSet(kSpaceClass)) {
      space = child;
    } else if (child->IsClassSet(kBlockClass) && !child->HasAttribute("data-for")) { // not data-for's hidden template
      blocks.push_back(child);
    }
  }
  // Until the page draws the window last set (the data model updates before the next layout), its measures are of
  // the old one.
  if (!space || blocks.size() != rows_.size() || std::abs(space->GetBox().GetSize().y - window_.TopSpace()) > 0.5f) {
    return;
  }
  const float space_top = space->GetAbsoluteOffset(ui::BoxArea::Content).y;
  const size_t begin = window_.Begin();
  Scrolled(page->GetScrollTop(), page->GetScrollHeight(), page->GetClientHeight(),
           [&](const size_t block) -> std::optional<float> {
             if (block < begin || block - begin >= blocks.size()) {
               return std::nullopt;
             }
             // From the top of the space's content to the top of the block's margin: what the space must be once
             // the blocks above it go.
             return blocks[block - begin]->GetAbsoluteOffset(ui::BoxArea::Margin).y - space_top;
           });
}

void DocumentModel::ApplyWindow() {
  const auto begin = all_rows_.begin();
  rows_.assign(begin + static_cast<std::ptrdiff_t>(window_.Begin()),
               begin + static_cast<std::ptrdiff_t>(window_.End()));
  for (Row& row : rows_) {
    if (!row.figure.nodes.empty()) {
      row.body_rml = FigureMarkup(row.figure);
    } else if (!row.table.empty()) {
      row.body_rml = TableMarkup(row.table);
    } else if (!row.styles.empty()) {
      row.body_rml = StyledTextMarkup(row.text, row.styles);
    }
  }
  top_space_ = Pixels(window_.TopSpace());
  DataModelHost& host = DataModelHost::Instance();
  host.Dirty(kModel, "document_blocks");
  host.Dirty(kModel, "document_top_space");
}

} // namespace pp::dude::view
