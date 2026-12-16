#pragma once

#include "common/Value.h"
#include "view/ChatWidgetTypes.h"
#include "view/types/Names.h"

namespace pp::dude::view {

FormWidgetState BuildFormWidgetState(const Object& config);
CalendarWidgetState BuildCalendarWidgetState(const Object& config);

} // namespace pp::dude::view
