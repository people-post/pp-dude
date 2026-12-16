#include "view/Theme.h"

#include "view/ViewSystem.h"

#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

AppearanceMode g_active_preference = AppearanceMode::System;

void ActivateResolvedTheme(ui::Context* context, bool dark) {
  if (!context) {
    return;
  }
  context->ActivateTheme("light", !dark);
  context->ActivateTheme("dark", dark);
  SetWindowFrameDark(dark); // the macOS window outline follows the theme
  for (int i = 0; i < context->GetNumDocuments(); ++i) {
    if (auto* document = context->GetDocument(i)) {
      document->UpdateDocument();
    }
  }
}

} // namespace

bool Theme::LoadBase(const std::string& rcss_path) {
  return ViewAssetExists(rcss_path);
}

AppearanceMode Theme::ParseAppearance(const std::string& value) {
  if (value == "light") {
    return AppearanceMode::Light;
  }
  if (value == "dark") {
    return AppearanceMode::Dark;
  }
  return AppearanceMode::System;
}

std::string Theme::ToAppearanceString(AppearanceMode mode) {
  switch (mode) {
    case AppearanceMode::Light:
      return "light";
    case AppearanceMode::Dark:
      return "dark";
    case AppearanceMode::System:
    default:
      return "system";
  }
}

bool Theme::ResolveDark(AppearanceMode preference) {
  switch (preference) {
    case AppearanceMode::Light:
      return false;
    case AppearanceMode::Dark:
      return true;
    case AppearanceMode::System:
    default:
      return SystemPrefersDark();
  }
}

void Theme::ApplyAppearance(ui::Context* context, AppearanceMode preference) {
  g_active_preference = preference;
  ActivateResolvedTheme(context, ResolveDark(preference));
  SetSystemAppearance(ToAppearanceString(preference));
}

void Theme::SyncSystemTheme(ui::Context* context) {
  if (g_active_preference != AppearanceMode::System) {
    return;
  }
  ApplyAppearance(context, AppearanceMode::System);
}

} // namespace pp::dude::view
