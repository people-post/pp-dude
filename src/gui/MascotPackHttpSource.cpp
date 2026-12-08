#include "gui/MascotPackHttpSource.h"

#include "gui/shell/MascotPackFile.h"

#include <memory>
#include <utility>

namespace pbr {

namespace {

MascotPackFetch Get(const MascotPackHttpGet& get, const std::string& base, const std::string_view path,
                    const size_t max_bytes) {
  MascotPackHttpRequest request;
  request.url = base + std::string(path);
  request.headers = {{"Accept", "application/json"}};
  request.max_bytes = max_bytes;
  request.timeout_s = 30;
  MascotPackHttpResponse response = get(request);
  MascotPackFetch fetch;
  if (response.status == 200) {
    fetch.body = std::move(response.body);
  } else {
    fetch.error = response.status == 0 ? response.error : "status " + std::to_string(response.status);
  }
  return fetch;
}

} // namespace

std::optional<MascotPackSource> MascotPackHttpSource(const std::string& base, MascotPackHttpGet get) {
  std::string trimmed = base;
  while (!trimmed.empty() && trimmed.back() == '/') {
    trimmed.pop_back();
  }
  if (trimmed.empty() || !get) {
    return std::nullopt;
  }
  auto shared = std::make_shared<const MascotPackHttpGet>(std::move(get));
  MascotPackSource source;
  source.name = "home-http";
  source.newest_key_list = [shared, trimmed]() { return Get(*shared, trimmed, kMascotKeysPath, kMascotKeysMaxBytes); };
  source.current_pack = [shared, trimmed]() { return Get(*shared, trimmed, kMascotPackPath, kMascotPackMaxBytes); };
  return source;
}

} // namespace pbr
