#pragma once

#include <string>

namespace pp::dude::view {

/** Mount element (ShellLayoutRml) that holds the picture preview; MountOverlayBody fills / clears it. */
inline constexpr const char* kPhotoPreviewMountId = "shell-photo-mount";

/**
 * What shows the moment a picture is tapped, until the system viewer is up: a spinner on the dimmed screen. No picture
 * (B203): the bubble only holds the small preview, blurred full screen; the viewer gets the full picture. A tap
 * anywhere closes it (`photo_preview_close`).
 */
inline std::string PhotoPreviewRml() {
  return "<div class=\"photo-preview\" data-model=\"window\" data-event-click=\"photo_preview_close()\">"
         "<div class=\"photo-preview-spinner\"></div></div>";
}

} // namespace pp::dude::view
