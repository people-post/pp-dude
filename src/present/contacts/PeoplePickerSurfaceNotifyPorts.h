#pragma once

#include "view/contacts/PeoplePickerSurfaceSnapshot.h"

#include <functional>
#include "present/types/Names.h"

namespace pp::dude::present {

struct PeoplePickerSurfaceNotifyPorts {
  std::function<void(const PeoplePickerSurfaceSnapshot&)> push_surface;
};

} // namespace pp::dude::present
