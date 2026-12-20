#pragma once

#include <ui/base/Types.h>

#include <vector>

namespace ui {
class Context;
class DataModelConstructor;
} // namespace ui

namespace pp::dude::view {

/**
 * The document page's model ("document", views/document.rml): the blocks of the file the top document page shows, or
 * a note when there are none. One model for every document page; its owner (present's DocumentPages) refills it when
 * another of them comes on top (projects/nav-stacks NV005). UI thread.
 */
class DocumentModel {
public:
  /** One block. `kind` names its look: h1, h2, h3, p, lines, item, quote, code or rule. */
  struct Row {
    ui::String kind;
    /** A list item's "•" or "2."; "" otherwise. */
    ui::String marker;
    ui::String text;
  };

  bool RegisterModel(ui::Context* context);
  /** Binds the fields into `ctor` (RegisterModel's, or a test's own model). */
  void Bind(ui::DataModelConstructor& ctor);

  /** Shows `rows`; with none, `note` says why. */
  void Show(std::vector<Row> rows, ui::String note);

  const std::vector<Row>& rows() const { return rows_; }
  const ui::String& note() const { return note_; }

private:
  std::vector<Row> rows_;
  ui::String note_;
};

} // namespace pp::dude::view
