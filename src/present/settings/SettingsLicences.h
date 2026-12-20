#pragma once

#include "present/document/Document.h"
#include "present/settings/ThirdPartyNotices.h"
#include "view/settings/LicencesModel.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Me → Help → Open-source licences (pp-specs cpp-source-layout CS023): the components the app ships, one row each,
 * read from the licences file the build joins (cmake/ThirdPartyNotices.cmake); a row gives that component's section as
 * a Markdown document (the joined file is long: one section at a time), which the controller opens on a document page.
 * It fills LicencesModel, whose fields are the settings model's. UI thread.
 */
class SettingsLicences {
public:
  /** Reads the whole file into `out`; false when the build has none. */
  using Reader = std::function<bool(std::string& out)>;

  /** The default reads the file from the app's assets (a development build: from the build folder). */
  explicit SettingsLicences(Reader read = {});

  /** What the settings model binds. */
  LicencesModel& model() { return model_; }
  /** Reads the file (the first time) and shows the list. */
  void Load();
  /** Row `index`'s section, titled with its component's name; nullopt for no such row. */
  std::optional<Document> Open(int index) const;

  const std::vector<LicencesModel::Row>& RowsForTest() const { return model_.rows(); }
  bool MissingForTest() const { return model_.missing(); }

  /** The file as the app ships it: the asset, or in a development build the one the configure wrote. */
  static bool ReadBundled(std::string& out);

private:
  Reader read_;
  bool loaded_ = false;
  std::string text_;
  std::vector<ThirdPartyNotice> notices_;
  LicencesModel model_;
};

} // namespace pp::dude::present
