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
 * Me → Help → Open-source licences as the settings model shows it: one row per component, or one component's text
 * in place of the list. Its owner fills it. UI thread.
 */
class LicencesModel {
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

  void Bind(ui::DataModelConstructor& ctor);

  /** The list; an empty one says the build has no licences file. */
  void ShowList(std::vector<Row> rows);
  /** One component's text in place of the list. */
  void ShowText(const std::vector<std::string>& paragraphs);
  /** Back to the list (nothing changes when it shows already). */
  void ShowListAgain();

  bool open() const { return open_; }
  bool missing() const { return missing_; }
  const std::vector<Row>& rows() const { return rows_; }
  const std::vector<Paragraph>& paragraphs() const { return paragraphs_; }

private:
  void DirtyAll() const;

  std::vector<Row> rows_;
  std::vector<Paragraph> paragraphs_;
  bool open_ = false;
  bool missing_ = false;
};

} // namespace pp::dude::view
