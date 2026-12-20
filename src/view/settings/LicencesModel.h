#pragma once

#include <ui/base/Types.h>

#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/**
 * Me → Help → Open-source licences as the settings model shows it: one row per component (a row's text opens on a
 * document page of its own). Its owner fills it. UI thread.
 */
class LicencesModel {
public:
  struct Row {
    ui::String name;
    /** The repository and tag whose notices list it ("pp-cpp-ui v0.9.3"). */
    ui::String part;
  };

  void Bind(ui::DataModelConstructor& ctor);

  /** The list; an empty one says the build has no licences file. */
  void ShowList(std::vector<Row> rows);

  bool missing() const { return missing_; }
  const std::vector<Row>& rows() const { return rows_; }

private:
  void DirtyAll() const;

  std::vector<Row> rows_;
  bool missing_ = false;
};

} // namespace pp::dude::view
