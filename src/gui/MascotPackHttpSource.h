#pragma once

#include "gui/MascotPackController.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "common/PbrCompat.h"

namespace pbr {

/**
 * The home provider's HTTP address as a mascot pack source (docs/contracts/MASCOT_PACKS.md § Sources): today the first
 * and only source, a mirror; what it serves is verified like any source's. These paths under its base, which the app
 * passes (today the selected backend table's client-compat address, BackendTable::client_compat_url). Placeholders: to
 * be confirmed by the API owner.
 */
inline constexpr std::string_view kMascotPackPath = "/v1/mascot/packs";
inline constexpr std::string_view kMascotKeysPath = "/v1/mascot/keys";

/** One HTTP GET as the source makes it: the URL and every header sent (nothing else), the size cap and the timeout. */
struct MascotPackHttpRequest {
  std::string url;
  std::map<std::string, std::string> headers;
  size_t max_bytes = 0;
  long timeout_s = 0;
};

/** What a GET got: the HTTP status (0: no answer, `error` says why) and the body. */
struct MascotPackHttpResponse {
  long status = 0;
  std::string body;
  std::string error;
};

/** The app's GET (HttpClient, public HTTPS only, no User-Agent). Worker thread. */
using MascotPackHttpGet = std::function<MascotPackHttpResponse(const MascotPackHttpRequest& request)>;

/**
 * The source "home-http": the key list at `<base>/v1/mascot/keys`, the pack at `<base>/v1/mascot/packs`, each asked
 * with `Accept: application/json` only (no token, cookie, account or device id, X-PP-Client or User-Agent) and its size
 * cap; only a 200 is an answer. Nullopt (no source) without a base or a GET.
 */
std::optional<MascotPackSource> MascotPackHttpSource(const std::string& base, MascotPackHttpGet get);

} // namespace pbr
