#include "view/document/DocumentModel.h"

#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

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
}

void DocumentModel::Show(std::vector<Row> rows, ui::String note) {
  rows_ = std::move(rows);
  note_ = rows_.empty() ? std::move(note) : ui::String();
  DataModelHost& host = DataModelHost::Instance();
  host.Dirty(kModel, "document_blocks");
  host.Dirty(kModel, "document_note");
}

} // namespace pp::dude::view
