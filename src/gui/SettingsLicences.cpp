#include "gui/SettingsLicences.h"

#include "foundation/platform/AssetIO.h"
#include "foundation/platform/IAssetLocator.h"
#include "gui/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pbr {

SettingsLicences::SettingsLicences(Reader read) : read_(std::move(read)) {
  if (!read_) {
    read_ = [](std::string& out) { return ReadBundled(out); };
  }
}

bool SettingsLicences::ReadBundled(std::string& out) {
  if (AssetIO::ReadText(IAssetLocator::Instance().Resolve(kThirdPartyNoticesAsset), out)) {
    return true;
  }
#ifdef PP_THIRD_PARTY_NOTICES_FILE
  // A development build reads its assets from the source tree; the joined file is in the build folder.
  return AssetIO::ReadText(PP_THIRD_PARTY_NOTICES_FILE, out);
#else
  return false;
#endif
}

void SettingsLicences::Bind(ui::DataModelConstructor& ctor) {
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

void SettingsLicences::Load() {
  Close();
  if (loaded_) {
    return;
  }
  loaded_ = true;
  if (!read_(text_)) {
    text_.clear();
  }
  notices_ = IndexThirdPartyNotices(text_);
  rows_.clear();
  rows_.reserve(notices_.size());
  for (const ThirdPartyNotice& notice : notices_) {
    rows_.push_back(Row{notice.name.c_str(), notice.part.c_str()});
  }
  missing_ = rows_.empty();
  DirtyAll();
}

bool SettingsLicences::Open(const int index) {
  if (index < 0 || static_cast<size_t>(index) >= notices_.size()) {
    return false;
  }
  const ThirdPartyNotice& notice = notices_[static_cast<size_t>(index)];
  paragraphs_.clear();
  for (std::string& paragraph :
       ThirdPartyNoticeParagraphs(std::string_view(text_).substr(notice.begin, notice.end - notice.begin))) {
    paragraphs_.push_back(Paragraph{std::move(paragraph)});
  }
  open_ = true;
  open_index_ = index;
  DirtyAll();
  return true;
}

void SettingsLicences::Close() {
  if (!open_ && paragraphs_.empty()) {
    return;
  }
  open_ = false;
  open_index_ = -1;
  paragraphs_.clear();
  DirtyAll();
}

std::string SettingsLicences::OpenName() const {
  return open_ ? notices_[static_cast<size_t>(open_index_)].name : std::string();
}

void SettingsLicences::DirtyAll() const {
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field : {"licence_rows", "licence_paragraphs", "licence_open", "licences_missing"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pbr
