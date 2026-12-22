#pragma once

#include "content/CasStore.h"
#include "delivery/RelayClients.h"
#include "common/Error.h"
#include "present/types/Names.h"
#include "present/settings/SettingsPortsViews.h"
#include "core/crypto/CryptoTypes.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pp::delivery {
class IChatBlobPeerClient;
} // namespace pp::delivery

namespace pp::dude::present {

/**
 * Me → Storage CAS workflows (P3/P4) on the profile's content store (the hub's). Content owns
 * tip/store/index; feature owns settings-facing orchestration. Application wires readiness only.
 */
Roe<std::vector<CasLibraryItemView>> ListCasLibraryForSettings(const CasStore& content, std::string filter);

Roe<void> ShareCasPubliclyForSettings(CasStore& content, const ByteVector& dek,
                                      const std::string& private_content_id_hex);

Roe<void> UnpublishCasForSettings(CasStore& content, const std::string& public_content_id_hex);

/**
 * Fetch a peer's public CAS tip and cache it. Never waits on the mesh: the blob fetch completes
 * asynchronously, the cache write runs on a worker, and `on_done` runs once (on that worker, or
 * inline for an immediate refusal) — callers hop to their own thread. The fetch holds `blob` until it
 * has answered, so the transport outlives a mesh detach or re-attach that happens meanwhile.
 */
void FetchCasPublicTipForSettingsAsync(std::shared_ptr<CasStore> content, std::shared_ptr<IChatBlobPeerClient> blob,
                                       const std::string& local_account_id, const std::string& tip,
                                       const std::string& peer_account_id, std::function<void(Roe<void>)> on_done);

} // namespace pp::dude::present
