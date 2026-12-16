#pragma once

#include "view/ContextMenuHost.h"

#include <functional>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/** The "Contact card" entry a chat's "+" menu ends with (phone card, iPad menu, computer menu). */
ContextMenuAction ContactCardAttachAction(std::function<void()> run);

/**
 * A computer's "+" (Kenneth 2026-11-29): a small menu, File first (the system file dialog opens only when it is
 * chosen), then Contact card.
 */
std::vector<ContextMenuAction> ComputerAttachActions(std::function<void()> file, std::function<void()> contact_card);

} // namespace pp::dude::view
