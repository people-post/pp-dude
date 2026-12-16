#include "present/settings/SettingsSections.h"

#include "present/settings/AboutSettingsSection.h"
#include "present/settings/AppearanceSettingsSection.h"
#include "present/settings/IntegrationsSettingsSection.h"
#include "present/settings/LlmSettingsSection.h"
#include "present/settings/NetworkSettingsSection.h"
#include "present/settings/StorageSettingsSection.h"
#include "present/types/Names.h"

namespace pp::dude::present {

std::vector<std::unique_ptr<SettingsSectionHandler>> CreateSettingsSections() {
  std::vector<std::unique_ptr<SettingsSectionHandler>> sections;
  sections.push_back(std::make_unique<LlmSettingsSection>());
  sections.push_back(std::make_unique<IntegrationsSettingsSection>());
  sections.push_back(std::make_unique<NetworkSettingsSection>());
  sections.push_back(std::make_unique<AppearanceSettingsSection>());
  sections.push_back(std::make_unique<StorageSettingsSection>());
  sections.push_back(std::make_unique<AboutSettingsSection>());
  return sections;
}

} // namespace pp::dude::present
