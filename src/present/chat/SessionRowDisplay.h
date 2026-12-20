#pragma once

#include "present/ChatPresenter.h"
#include "present/types/Names.h"
#include "view/ChatWidgetTypes.h"

namespace pp::dude::present {

/** One chats-list row as the RML binds it (letter avatar, or the person's photo when `icon_path` is set). */
SessionDisplayRow ToSessionDisplayRow(const ChatSessionRow& from);

} // namespace pp::dude::present
