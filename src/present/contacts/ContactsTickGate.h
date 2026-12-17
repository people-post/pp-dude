#pragma once

#include "view/ShellTypes.h"
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Whether the main loop ticks ContactsController. Its Tick runs the Add contact search's 300 ms debounce and the
 * contact page's edits, so it must run whenever one of those pages is up, not only on the wide layout's Contacts tab:
 * phones have no Contacts tab, and its pages are pushed on any tab's stack. `page_open`: a page of Contacts' is pushed
 * (the list, a contact).
 */
inline bool ShouldTickContacts(const NavTab nav_tab, const bool page_open, const bool add_contact_open) {
  return nav_tab == NavTab::Contacts || page_open || add_contact_open;
}

} // namespace pp::dude::present
