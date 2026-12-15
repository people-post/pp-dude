#pragma once

#include "feature/settings/SettingsSectionHandler.h"
#include "common/PbrCompat.h"

namespace pbr {

class SessionStore;

/** Writes the close-notice choice to machine.json (its other settings are kept) and to the session's snapshot. */
Roe<void> SaveCloseNoticeDismissed(SessionStore& store, bool dismissed);

class AboutSettingsSection final : public SettingsSectionHandler {
public:
  const char* Id() const override;
  SettingsSectionListItem ListItem() const override;
  SettingsFlushMode FlushMode() const override;
  bool IsWritable() const override;

  void SyncFromSession(const BootstrapResult& bootstrap, SettingsUiState& state) override;
  bool IsPersisted(const SettingsUiState& state, const BootstrapResult& bootstrap) const override;
  Roe<void> Flush(SettingsUiState& state, SessionStore& store) override;
  void ResetToDefaults(SettingsUiState& state, const SessionStore& store) override;
};

} // namespace pbr
