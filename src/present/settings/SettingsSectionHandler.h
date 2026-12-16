#pragma once

#include "config/BootstrapTypes.h"
#include "config/SessionStore.h"
#include "common/Error.h"
#include "present/settings/SettingsUiState.h"
#include "present/types/Names.h"

namespace pp::dude::present {

enum class SettingsFlushMode {
  Debounced,
  Immediate,
};

class SettingsSectionHandler {
public:
  virtual ~SettingsSectionHandler() = default;

  virtual const char* Id() const = 0;
  virtual SettingsSectionListItem ListItem() const = 0;
  virtual SettingsFlushMode FlushMode() const = 0;
  virtual bool IsWritable() const { return true; }

  virtual void SyncFromSession(const BootstrapResult& bootstrap, SettingsUiState& state) = 0;
  virtual bool IsPersisted(const SettingsUiState& state, const BootstrapResult& bootstrap) const = 0;
  virtual Roe<void> Flush(SettingsUiState& state, SessionStore& store) = 0;
  virtual void ResetToDefaults(SettingsUiState& state, const SessionStore& store) = 0;
};

} // namespace pp::dude::present
