#include "present/settings/SettingsLicences.h"

#include "platform/AssetIO.h"
#include "platform/IAssetLocator.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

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
  std::vector<LicencesModel::Row> rows;
  rows.reserve(notices_.size());
  for (const ThirdPartyNotice& notice : notices_) {
    rows.push_back(LicencesModel::Row{notice.name.c_str(), notice.part.c_str()});
  }
  model_.ShowList(std::move(rows));
}

bool SettingsLicences::Open(const int index) {
  if (index < 0 || static_cast<size_t>(index) >= notices_.size()) {
    return false;
  }
  const ThirdPartyNotice& notice = notices_[static_cast<size_t>(index)];
  model_.ShowText(ThirdPartyNoticeParagraphs(std::string_view(text_).substr(notice.begin, notice.end - notice.begin)));
  open_index_ = index;
  return true;
}

void SettingsLicences::Close() {
  open_index_ = -1;
  model_.ShowListAgain();
}

std::string SettingsLicences::OpenName() const {
  return model_.open() ? notices_[static_cast<size_t>(open_index_)].name : std::string();
}

} // namespace pp::dude::present
