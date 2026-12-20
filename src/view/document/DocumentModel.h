#pragma once

#include "view/document/DocumentMarkup.h"
#include "view/document/DocumentWindow.h"

#include <ui/base/Types.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace ui {
class Context;
class DataModelConstructor;
class Element;
} // namespace ui

namespace pp::dude::view {

/**
 * The document page's model ("document", views/document.rml): the blocks of the file the top document page shows, or
 * a note when there are none. One model for every document page; its owner (present's DocumentPages) refills it when
 * another of them comes on top (projects/nav-stacks NV005). A long document is drawn a window of chunks at a time
 * (DocumentWindow), moved as the reader scrolls near either end. UI thread.
 */
class DocumentModel {
public:
  /** One block. `kind` names its look: h1, h2, h3, p, lines, item, quote, code, rule or table. */
  struct Row {
    ui::String kind;
    /** A list item's "•" or "2."; "" otherwise. */
    ui::String marker;
    ui::String text;
    /** Where `text` is bold, italic or code; empty when it is all plain. */
    std::vector<StyleRun> styles;
    /** A table's rows of cells; `text` is the same table as text. */
    std::vector<std::vector<TableCell>> table;
    /** A figure's nodes (IR010); `text` is its words. */
    Figure figure;
    /**
     * What the page draws in place of `text` when the block is styled, a table or a figure (DocumentMarkup); ""
     * otherwise. Only the rows drawn have it: it is made when the window takes them.
     */
    ui::String body_rml;

    bool operator==(const Row&) const = default;
  };

  bool RegisterModel(ui::Context* context);
  /** Binds the fields into `ctor` (RegisterModel's, or a test's own model). */
  void Bind(ui::DataModelConstructor& ctor);

  /**
   * Shows `rows`; with none, `note` says why. `open_elsewhere`: the page offers "Open in another app". `lead`, said
   * above the rows when there are some: a simple view says so. The same rows again (the page back on top) keep the
   * window where the reader left it; others start at the top.
   */
  void Show(std::vector<Row> rows, ui::String note, bool open_elsewhere = false, ui::String lead = {});
  /**
   * The page scrolled to `scroll_top` of `scroll_height` in a viewport `client_height` tall: near the bottom the window
   * takes the next chunk (`space_before`, as DocumentWindow::GrowDown), near the top the chunk above. True when the
   * window moved. The view's scroll event calls it with the page's measures.
   */
  bool Scrolled(float scroll_top, float scroll_height, float client_height,
                const std::function<std::optional<float>(size_t block)>& space_before);
  /** "Open in another app" was pressed (document_open_elsewhere). */
  void SetOnOpenElsewhere(std::function<void()> on_open_elsewhere) {
    on_open_elsewhere_ = std::move(on_open_elsewhere);
  }

  /** The rows drawn: all of a short document's, a window of a long one's. */
  const std::vector<Row>& rows() const { return rows_; }
  size_t total_rows() const { return all_rows_.size(); }
  size_t first_row() const { return window_.Begin(); }
  /** The space drawn above the first row, in the page's pixels ("12.5px"). */
  const ui::String& top_space() const { return top_space_; }
  const ui::String& note() const { return note_; }
  const ui::String& lead() const { return lead_; }
  bool open_elsewhere() const { return open_elsewhere_; }

private:
  /** The view's scroll event: the page's measures, once the page shows the window last set. */
  void OnScroll(ui::Element* page);
  void ApplyWindow();

  std::vector<Row> all_rows_;
  DocumentWindow window_;
  std::vector<Row> rows_;
  ui::String top_space_ = "0px";
  ui::String note_;
  ui::String lead_;
  bool open_elsewhere_ = false;
  std::function<void()> on_open_elsewhere_;
};

} // namespace pp::dude::view
