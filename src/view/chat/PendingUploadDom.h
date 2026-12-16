#pragma once

#include <string>

namespace ui {
class Element;
}

namespace pp::dude::view {

/**
 * Writes `percent` into upload item `id`'s bubble mounted under `root` (PendingRingElementId, PendingPercentElementId):
 * the ring's decorator (when the ring is in use) and the percent line. False when it is not mounted; the row's next
 * drawing shows the stored percent then.
 */
bool DrawPendingProgress(ui::Element* root, const std::string& id, int percent);
/** Takes upload item `id`'s thumbnail out of its bubble mounted under `root` (the app locked: its file is gone). */
void DropPendingThumbnail(ui::Element* root, const std::string& id);

} // namespace pp::dude::view
