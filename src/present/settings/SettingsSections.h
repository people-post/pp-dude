#pragma once

#include "present/settings/SettingsSectionHandler.h"

#include <memory>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

std::vector<std::unique_ptr<SettingsSectionHandler>> CreateSettingsSections();

} // namespace pp::dude::present
