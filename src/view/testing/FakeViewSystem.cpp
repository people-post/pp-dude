// The view's system ports (view/ViewSystem.h) for the view's own tests: text reads as its key, a document as it is,
// assets come from the source tree's assets folder (PP_BROWSER_ASSETS_DIR, or the path as given), the platform is a
// desktop other than a Mac, no clipboard change count, the rest does nothing. Target pp_dude_view_fake_system.

#include "view/ViewSystem.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace pp::dude::view {

std::string ViewText(std::string_view key, const ViewTextArgs&) {
  return std::string(key);
}

std::string ViewDocumentText(std::string_view body) {
  return std::string(body);
}

std::string ViewAssetPath(const std::string& relative) {
#ifdef PP_BROWSER_ASSETS_DIR
  return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
#else
  return relative;
#endif
}

bool ReadViewAsset(const std::string& path, std::string& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  std::ostringstream text;
  text << in.rdbuf();
  out = text.str();
  return true;
}

bool ViewAssetExists(const std::string& path) {
  std::error_code error;
  return std::filesystem::exists(path, error);
}

void PlayViewHaptic(ViewHaptic) {}

ViewPlatform CurrentViewPlatform() {
  return ViewPlatform::Desktop;
}

bool ViewOnMac() {
  return false;
}

bool SystemPrefersDark() {
  return false;
}

std::optional<long> ClipboardChangeCount() {
  return std::nullopt;
}

void SetWindowFrameDark(bool) {}

void SetSystemAppearance(std::string_view) {}

} // namespace pp::dude::view
