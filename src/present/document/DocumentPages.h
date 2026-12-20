#pragma once

#include "present/document/Document.h"
#include "present/document/DocumentBlocks.h"
#include "view/document/DocumentModel.h"
#include "view/shell/ShellNavigationPorts.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * Document pages: a file shown on a page of its own ("document", views/document.rml), pushed like any page, so its back
 * and its swipe are the stack's. Each page keeps its document read into blocks as its route (projects/nav-stacks
 * NV005): the one model shows the top page's and is filled again from the route when a page comes back on top, never
 * read again. Text, Markdown and PDF (DocumentBlocks).
 *
 * A chat's attachment read in the app (projects/in-app-reader) is one more such page: it offers "Open in another app"
 * (IR002), and the lock, a sign-out and a profile switch pop it and clear what the model showed of it (IR008). UI
 * thread.
 */
class DocumentPages {
public:
  /** The page's view key. */
  static constexpr const char* kKey = "document";

  DocumentPages();

  bool RegisterModel(ui::Context* context) { return model_.RegisterModel(context); }
  void BindShellNavigation(const view::ShellNavigationPorts& shell) { shell_ = shell; }
  /** "Open in another app" on an attachment's page: the chat screen opens that attachment (IR002). */
  void BindOpenElsewhere(std::function<void(const DocumentSource& source)> open_elsewhere) {
    open_elsewhere_ = std::move(open_elsewhere);
  }

  /** Pushes a page showing `document` (read here, once) over what shows; returns its page id (0 when no shell). */
  int Open(const Document& document);
  /** Pushes a page showing `document`, read already (an attachment's, on a worker); returns its page id. */
  int OpenRead(ReadDocument document);
  /**
   * The lock, a sign-out, a profile switch (IR008): every page read from an attachment is popped and forgotten, and
   * the model drops what it showed of one. The app's own texts (licences, Help) stay.
   */
  void DropAttachmentPages();

  /** The shell's notices for this view's pages (ShellHost::SetOnPageShown, SetOnTransientPopped, SetEntryTitles). */
  void OnPageShown(int page_id);
  void OnPagePopped(int page_id);
  /** Page `page_id`'s title in the bar: its document's. */
  std::string PageTitle(int page_id) const;

  const view::DocumentModel& ModelForTest() const { return model_; }
  /** Presses the page's "Open in another app", as the view's event does. */
  void PressOpenElsewhereForTest() { OpenElsewhere(); }

private:
  void Show(const ReadDocument& document);
  void OpenElsewhere();

  view::ShellNavigationPorts shell_;
  std::map<int, ReadDocument> pages_;
  view::DocumentModel model_;
  /** The attachment the model shows (none: the app's own text, or nothing). */
  std::optional<DocumentSource> shown_source_;
  std::function<void(const DocumentSource& source)> open_elsewhere_;
};

} // namespace pp::dude::present
