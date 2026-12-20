#include "view/document/DocumentModel.h"

#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Event.h>

#include <utility>

namespace pp::dude::view {

namespace {

constexpr const char* kModel = "document";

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
  }
  ctor.RegisterArray<std::vector<Row>>();
  ctor.Bind("document_blocks", &rows_);
  ctor.Bind("document_note", &note_);
  ctor.Bind("document_open_elsewhere", &open_elsewhere_);
  ctor.BindEventCallback("document_open_elsewhere", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
    if (on_open_elsewhere_) {
      on_open_elsewhere_();
    }
  });
}

void DocumentModel::Show(std::vector<Row> rows, ui::String note, const bool open_elsewhere) {
  rows_ = std::move(rows);
  note_ = rows_.empty() ? std::move(note) : ui::String();
  open_elsewhere_ = open_elsewhere;
  DataModelHost& host = DataModelHost::Instance();
  host.Dirty(kModel, "document_blocks");
  host.Dirty(kModel, "document_note");
  host.Dirty(kModel, "document_open_elsewhere");
}

} // namespace pp::dude::view
