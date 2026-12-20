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

std::optional<Document> SettingsLicences::Open(const int index) const {
  if (index < 0 || static_cast<size_t>(index) >= notices_.size()) {
    return std::nullopt;
  }
  const ThirdPartyNotice& notice = notices_[static_cast<size_t>(index)];
  return Document{notice.name, DocumentFormat::Markdown, text_.substr(notice.begin, notice.end - notice.begin)};
}

} // namespace pp::dude::present
