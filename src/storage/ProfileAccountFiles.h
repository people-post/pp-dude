#pragma once

#include <string>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {

/**
 * Whether a profile directory holds anything of an account (DEV/DESIGN-register-later.md, fact 2): the files that
 * only exist once a vault has been made and an identity lived here — never the ones a fresh profile writes before
 * its vault (manifest.json, backends/{id}/ with its relay files, preferences.json, our_relays.json, relay_pins.json,
 * mesh_*.json, cache/, home_brief.json …). A deny-list, not an allow-list: a fresh profile is not empty.
 *
 * Account files (docs/contracts/DATA_LAYOUT.md): vault.bin, identity.enc, own_card.enc, secrets.enc, grace.bin,
 * biometric.bin, contacts.json, relay_inbox_cursor.json, initiation_billing.json, payment_promises.json,
 * attachment_suppressions.json, provider_receipts.json, relay_offer_marks.json, object_index.db, our_node_relays.json, operator_key.enc, threads/ (the chat store: profile.db and each thread.db, the AI's
 * picture and voice drafts), cas/ (attachments), blob_cipher/ (attachments in flight), backends/{id}/registration.enc and
 * backends/{id}/account_locker.json.
 *
 * None of the names is written on a fresh install before its vault exists: the stores that write them need the DEK, a
 * registered account or a user action (checked against pp-cpp-core / pp-cpp-comms, 2026-12-10); object_index.db opens
 * on the first content (CAS) use. client_compat.json is written before the vault and is NOT listed. services.json
 * is NOT listed either: SessionStore::Initialize writes it before any vault when the machine-wide config.json holds a
 * user-set promoted MCP; it counts only for ProfileHasUserSettingsFiles.
 *
 * `relative_paths`: the profile's top-level names and each backends/{id}/{name}, '/'-separated (ListProfileEntries).
 * Pure: names only, nothing is read.
 */
bool ProfileHasAccountFiles(const std::vector<std::string>& relative_paths);

/**
 * Whether the listed names show something the person set up by hand that a reset would lose: a typed model API key
 * (`secrets.enc`, removed when nothing is kept) or chosen services (`services.json`). The "nothing to lose" check of
 * "I already have an account" counts these as content. Pure: names only.
 */
bool ProfileHasUserSettingsFiles(const std::vector<std::string>& relative_paths);

/**
 * The names ProfileHasAccountFiles looks at, listed (never read): the top level of `profile_dir` and one level inside
 * each backends/{id}/. A missing or unreadable directory lists nothing (see ProfileDirHasAccountFiles for the check).
 */
std::vector<std::string> ListProfileEntries(const std::string& profile_dir);

/**
 * ProfileHasAccountFiles over the directory itself, failing safe: an empty path, or any listing error (an unreadable
 * directory, an error half way through) counts as "has account files", so the fork is shown and nothing silent
 * happens over data that could not be looked at. A directory that does not exist has none.
 */
bool ProfileDirHasAccountFiles(const std::string& profile_dir);

} // namespace pp::dude::storage
