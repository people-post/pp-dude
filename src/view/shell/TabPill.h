#pragma once

#include "view/shell/TabPillSlide.h"

#include <ui/dom/Element.h>

#include <string>

namespace pp::dude::view {

/**
 * The phone tab bar's pill in the document (docs/ui/WINDOW_SHELL.md § Phone tabs): places the pill of a freshly
 * mounted bar and lets it slide (TabPillSlide decides when). The shell calls it; it says when frames must keep coming,
 * since an idle phone draws none of its own.
 */
class TabPill {
public:
  /** The bar was mounted into `document` showing `tab` (a `nav_bar_tab` value), before the engine styled it. True
   *  while the pill waits at its old segment: frames must keep coming. */
  bool OnBarMounted(ui::Element* document, const std::string& tab);

  /** One frame went by. True while frames must keep coming. */
  bool OnFrame(ui::Element* document);

private:
  TabPillSlide slide_;
};

} // namespace pp::dude::view
