#include "view/settings/LicencesModel.h"

#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

void LicencesModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("name", &Row::name);
    row.RegisterMember("part", &Row::part);
  }
  ctor.RegisterArray<std::vector<Row>>();
  ctor.Bind("licence_rows", &rows_);
  ctor.Bind("licences_missing", &missing_);
}

void LicencesModel::ShowList(std::vector<Row> rows) {
  rows_ = std::move(rows);
  missing_ = rows_.empty();
  DirtyAll();
}

void LicencesModel::DirtyAll() const {
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field : {"licence_rows", "licences_missing"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pp::dude::view
