#pragma once

#include <string>
#include <vector>

namespace pbr {

/**
 * Whether a profile directory holds anything of an account (DEV/DESIGN-register-later.md, fact 2): the files that
 * only exist once a vault has been made and an identity lived here — never the ones a fresh profile writes before
 * its vault (manifest.json, backends/{id}/ with its relay files, preferences.json, our_relays.json, relay_pins.json,
 * mesh_*.json, cache/, home_brief.json …). A deny-list, not an allow-list: a fresh profile is not empty.
 *
 * Account files (docs/contracts/DATA_LAYOUT.md): vault.bin, identity.enc, own_card.enc, secrets.enc, grace.bin,
 * biometric.bin, contacts.json, relay_inbox_cursor.json, initiation_billing.json, payment_promises.json,
 * attachment_suppressions.json, services.json, threads/ (the chat store: profile.db and each thread.db, the AI's
 * picture and voice drafts), cas/ (attachments), blob_cipher/ (attachments in flight), backends/{id}/registration.enc.
 *
 * `relative_paths`: the profile's top-level names and each backends/{id}/{name}, '/'-separated (ListProfileEntries).
 * Pure: names only, nothing is read.
 */
bool ProfileHasAccountFiles(const std::vector<std::string>& relative_paths);

/**
 * The names ProfileHasAccountFiles looks at, listed (never read): the top level of `profile_dir` and one level inside
 * each backends/{id}/. A missing or unreadable directory lists nothing.
 */
std::vector<std::string> ListProfileEntries(const std::string& profile_dir);

} // namespace pbr
