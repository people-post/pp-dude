#include "view/settings/LicencesView.h"

#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

void LicencesView::Bind(ui::DataModelConstructor& ctor) {
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("name", &Row::name);
    row.RegisterMember("part", &Row::part);
  }
  ctor.RegisterArray<std::vector<Row>>();
  if (auto paragraph = ctor.RegisterStruct<Paragraph>()) {
    paragraph.RegisterMember("text", &Paragraph::text);
  }
  ctor.RegisterArray<std::vector<Paragraph>>();
  ctor.Bind("licence_rows", &rows_);
  ctor.Bind("licence_paragraphs", &paragraphs_);
  ctor.Bind("licence_open", &open_);
  ctor.Bind("licences_missing", &missing_);
}

void LicencesView::ShowList(std::vector<Row> rows) {
  rows_ = std::move(rows);
  missing_ = rows_.empty();
  open_ = false;
  paragraphs_.clear();
  DirtyAll();
}

void LicencesView::ShowText(const std::vector<std::string>& paragraphs) {
  paragraphs_.clear();
  paragraphs_.reserve(paragraphs.size());
  for (const std::string& paragraph : paragraphs) {
    paragraphs_.push_back(Paragraph{paragraph.c_str()});
  }
  open_ = true;
  DirtyAll();
}

void LicencesView::ShowListAgain() {
  if (!open_ && paragraphs_.empty()) {
    return;
  }
  open_ = false;
  paragraphs_.clear();
  DirtyAll();
}

void LicencesView::DirtyAll() const {
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field : {"licence_rows", "licence_paragraphs", "licence_open", "licences_missing"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pp::dude::view
