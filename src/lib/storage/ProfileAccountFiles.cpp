#include "lib/storage/ProfileAccountFiles.h"

#include <array>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace pbr {

namespace {

constexpr std::array<std::string_view, 15> kAccountTopLevel = {
    "vault.bin",
    "identity.enc",
    "own_card.enc",
    "secrets.enc",
    "grace.bin",
    "biometric.bin",
    "contacts.json",
    "relay_inbox_cursor.json",
    "initiation_billing.json",
    "payment_promises.json",
    "attachment_suppressions.json",
    "services.json",
    "threads",
    "cas",
    "blob_cipher",
};

constexpr std::string_view kBackendsPrefix = "backends/";
constexpr std::string_view kRegistration = "/registration.enc";

bool IsAccountEntry(std::string_view path) {
  while (!path.empty() && path.back() == '/') {
    path.remove_suffix(1); // a directory listed as "threads/"
  }
  for (const std::string_view name : kAccountTopLevel) {
    if (path == name) {
      return true;
    }
  }
  // backends/{id}/registration.enc: exactly one level ({id} has no '/').
  if (path.size() <= kBackendsPrefix.size() + kRegistration.size() ||
      path.substr(0, kBackendsPrefix.size()) != kBackendsPrefix ||
      path.substr(path.size() - kRegistration.size()) != kRegistration) {
    return false;
  }
  const std::string_view id =
      path.substr(kBackendsPrefix.size(), path.size() - kBackendsPrefix.size() - kRegistration.size());
  return id.find('/') == std::string_view::npos;
}

} // namespace

bool ProfileHasAccountFiles(const std::vector<std::string>& relative_paths) {
  for (const std::string& path : relative_paths) {
    if (IsAccountEntry(path)) {
      return true;
    }
  }
  return false;
}

std::vector<std::string> ListProfileEntries(const std::string& profile_dir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(std::filesystem::path(profile_dir), ec), end; !ec && it != end;
       it.increment(ec)) {
    const std::string name = it->path().filename().string();
    out.push_back(name);
    if (name != "backends") {
      continue;
    }
    std::error_code backends_ec;
    for (std::filesystem::directory_iterator backend(it->path(), backends_ec), backends_end;
         !backends_ec && backend != backends_end; backend.increment(backends_ec)) {
      const std::string id = backend->path().filename().string();
      std::error_code inner_ec;
      for (std::filesystem::directory_iterator inner(backend->path(), inner_ec), inner_end;
           !inner_ec && inner != inner_end; inner.increment(inner_ec)) {
        out.push_back("backends/" + id + "/" + inner->path().filename().string());
      }
    }
  }
  return out;
}

} // namespace pbr
