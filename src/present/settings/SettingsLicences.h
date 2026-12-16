#pragma once

#include "present/settings/ThirdPartyNotices.h"
#include "view/settings/LicencesModel.h"

#include <functional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Me → Help → Open-source licences (pp-specs cpp-source-layout CS023): the components the app ships, one row each,
 * read from the licences file the build joins (cmake/ThirdPartyNotices.cmake); a row opens that component's text alone
 * (the joined file is long: one section at a time). It fills LicencesModel, whose fields are the settings model's; the
 * controller pushes and pops the pages and titles them. UI thread.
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
  /** Shows row `index`'s text in place of the list; false (nothing changes) for no such row. */
  bool Open(int index);
  /** Back to the list. */
  void Close();
  bool IsOpen() const { return model_.open(); }
  /** The open component's name ("" when the list shows). */
  std::string OpenName() const;

  const std::vector<LicencesModel::Row>& RowsForTest() const { return model_.rows(); }
  const std::vector<LicencesModel::Paragraph>& ParagraphsForTest() const { return model_.paragraphs(); }
  bool MissingForTest() const { return model_.missing(); }

  /** The file as the app ships it: the asset, or in a development build the one the configure wrote. */
  static bool ReadBundled(std::string& out);

private:
  Reader read_;
  bool loaded_ = false;
  std::string text_;
  std::vector<ThirdPartyNotice> notices_;
  int open_index_ = -1;
  LicencesModel model_;
};

} // namespace pp::dude::present
