#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsSectionHandler.h"

#include <string>
#include <string_view>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

std::string GroupInvitePolicyDisplayLabel(const std::string& policy);
std::string CallInvitePolicyDisplayLabel(const std::string& policy);
/** "Every time" / "5 minutes" / "15 minutes" / "1 hour" / "Always" (kUnlockGraceAlways) for the PIN grace window (#21). */
std::string UnlockGraceDisplayLabel(int minutes);
/** The auto-lock choices the chooser offers, in order; "until the phone restarts" (kUnlockGraceAlways) is last. */
std::vector<int> OfferedUnlockGraceMinutes();
/** "Unlock with Face ID" / "… Touch ID" / "… fingerprint" for the sensor `kind` (face / touch / fingerprint). */
std::string BiometricSwitchLabel(const std::string& kind);
inline bool ScreenProtectionAvailableForOs(const std::string_view os) {
  return os != "linux";
}
/** Saves the Security switch immediately, touching only the screen-protection preference. */
Roe<void> ToggleScreenProtectionPreference(SettingsUiState& state, SessionStore& store);

class SecuritySettingsSection final : public SettingsSectionHandler {
public:
  void BindPorts(SettingsCommands* commands);

  const char* Id() const override;
  SettingsSectionListItem ListItem() const override;
  SettingsFlushMode FlushMode() const override;
  bool IsWritable() const override { return true; }

  void SyncFromSession(const BootstrapResult& bootstrap, SettingsUiState& state) override;
  bool IsPersisted(const SettingsUiState& state, const BootstrapResult& bootstrap) const override;
  Roe<void> Flush(SettingsUiState& state, SessionStore& store) override;
  void ResetToDefaults(SettingsUiState& state, const SessionStore& store) override;

  /** Clears remembered Always/Never tool decisions back to Ask defaults. */
  Roe<void> ResetToolPermissions(SettingsUiState& state, SessionStore& store);

private:
  SettingsCommands* commands_ = nullptr;
};

} // namespace pp::dude::present
