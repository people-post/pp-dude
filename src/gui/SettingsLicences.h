#pragma once

#include "feature/settings/ThirdPartyNotices.h"

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include <vector>

namespace ui {
class DataModelConstructor;
}

namespace pbr {

/**
 * Me → Help → Open-source licences (pp-specs cpp-source-layout CS023): the components the app ships, one row each,
 * read from the licences file the build joins (cmake/ThirdPartyNotices.cmake); a row opens that component's text alone
 * (the joined file is long: one section at a time). Its fields are the settings model's; the controller pushes and
 * pops the pages and titles them. UI thread.
 */
class SettingsLicences {
public:
  struct Row {
    ui::String name;
    /** The repository and tag whose notices list it ("pp-cpp-ui v0.9.3"). */
    ui::String part;
  };
  /** One paragraph of the open component's text (a struct: the model's arrays hold structs). */
  struct Paragraph {
    ui::String text;
  };
  /** Reads the whole file into `out`; false when the build has none. */
  using Reader = std::function<bool(std::string& out)>;

  /** The default reads the file from the app's assets (a development build: from the build folder). */
  explicit SettingsLicences(Reader read = {});

  void Bind(ui::DataModelConstructor& ctor);
  /** Reads the file (the first time) and shows the list. */
  void Load();
  /** Shows row `index`'s text in place of the list; false (nothing changes) for no such row. */
  bool Open(int index);
  /** Back to the list. */
  void Close();
  bool IsOpen() const { return open_; }
  /** The open component's name ("" when the list shows). */
  std::string OpenName() const;

  const std::vector<Row>& RowsForTest() const { return rows_; }
  const std::vector<Paragraph>& ParagraphsForTest() const { return paragraphs_; }
  bool MissingForTest() const { return missing_; }

  /** The file as the app ships it: the asset, or in a development build the one the configure wrote. */
  static bool ReadBundled(std::string& out);

private:
  void DirtyAll() const;

  Reader read_;
  bool loaded_ = false;
  std::string text_;
  std::vector<ThirdPartyNotice> notices_;
  std::vector<Row> rows_;
  std::vector<Paragraph> paragraphs_;
  bool open_ = false;
  int open_index_ = -1;
  /** The build has no licences file (or it lists nothing): the page says so. */
  bool missing_ = false;
};

} // namespace pbr
