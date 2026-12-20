#pragma once

#include "present/document/Document.h"
#include "view/document/DocumentModel.h"
#include "view/shell/ShellNavigationPorts.h"

#include <map>
#include <string>

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * Document pages: a file shown on a page of its own ("document", views/document.rml), pushed like any page, so its back
 * and its swipe are the stack's. Each page keeps its Document as its route (projects/nav-stacks NV005); the one model
 * shows the top page's and is filled again from the route when a page comes back on top. Text, Markdown and PDF
 * (DocumentBlocks). UI thread.
 */
class DocumentPages {
public:
  /** The page's view key. */
  static constexpr const char* kKey = "document";

  bool RegisterModel(ui::Context* context) { return model_.RegisterModel(context); }
  void BindShellNavigation(const view::ShellNavigationPorts& shell) { shell_ = shell; }

  /** Pushes a page showing `document` over what shows; returns its page id (0 when there is no shell). */
  int Open(Document document);

  /** The shell's notices for this view's pages (ShellHost::SetOnPageShown, SetOnTransientPopped, SetEntryTitles). */
  void OnPageShown(int page_id);
  void OnPagePopped(int page_id);
  /** Page `page_id`'s title in the bar: its document's. */
  std::string PageTitle(int page_id) const;

  const view::DocumentModel& ModelForTest() const { return model_; }

private:
  void Show(const Document& document);

  view::ShellNavigationPorts shell_;
  std::map<int, Document> pages_;
  view::DocumentModel model_;
};

} // namespace pp::dude::present
