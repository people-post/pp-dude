#pragma once

#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** Registers the chat rows' and turn widgets' structs and arrays (ChatWidgetTypes.h) with a data model. */
void RegisterChatWidgetDataTypes(ui::DataModelConstructor& ctor);

} // namespace pp::dude::view
