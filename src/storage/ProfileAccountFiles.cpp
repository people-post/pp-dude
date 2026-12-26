#include "storage/ProfileAccountFiles.h"

#include <array>
#include <filesystem>
#include <string_view>
#include <system_error>
#include "storage/types/Names.h"

namespace pp::dude::storage {

namespace {

constexpr std::array<std::string_view, 19> kAccountTopLevel = {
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
    "provider_receipts.json",
    "relay_offer_marks.json",
    "object_index.db",
    "our_node_relays.json",
    "operator_key.enc",
    "threads",
    "cas",
    "blob_cipher",
};

constexpr std::string_view kBackendsPrefix = "backends/";
constexpr std::array<std::string_view, 2> kBackendFiles = {"/registration.enc", "/account_locker.json"};

bool IsAccountEntry(std::string_view path) {
  while (!path.empty() && path.back() == '/') {
    path.remove_suffix(1); // a directory listed as "threads/"
  }
  for (const std::string_view name : kAccountTopLevel) {
    if (path == name) {
      return true;
    }
  }
  // backends/{id}/registration.enc and backends/{id}/account_locker.json: exactly one level ({id} has no '/').
  if (path.substr(0, kBackendsPrefix.size()) != kBackendsPrefix) {
    return false;
  }
  for (const std::string_view file : kBackendFiles) {
    if (path.size() <= kBackendsPrefix.size() + file.size() || path.substr(path.size() - file.size()) != file) {
      continue;
    }
    const std::string_view id = path.substr(kBackendsPrefix.size(), path.size() - kBackendsPrefix.size() - file.size());
    if (id.find('/') == std::string_view::npos) {
      return true;
    }
  }
  return false;
}

/** Lists `dir`'s entries into `out`; false on any error but a missing directory (nothing is there to list). */
bool ListInto(const std::filesystem::path& dir, std::vector<std::string>& out, const std::string& prefix,
              const bool descend) {
  std::error_code ec;
  std::filesystem::directory_iterator it(dir, ec);
  if (ec) {
    return ec == std::errc::no_such_file_or_directory;
  }
  std::filesystem::directory_iterator end;
  for (; it != end; it.increment(ec)) {
    if (ec) {
      return false;
    }
    const std::string name = it->path().filename().string();
    out.push_back(prefix + name);
    if (!descend || name != "backends") {
      continue;
    }
    std::error_code backends_ec;
    std::filesystem::directory_iterator backend(it->path(), backends_ec);
    if (backends_ec) {
      return false;
    }
    std::filesystem::directory_iterator backends_end;
    for (; backend != backends_end; backend.increment(backends_ec)) {
      if (backends_ec) {
        return false;
      }
      if (!ListInto(backend->path(), out, "backends/" + backend->path().filename().string() + "/", false)) {
        return false;
      }
    }
    if (backends_ec) {
      return false;
    }
  }
  return !ec;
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

bool ProfileHasUserSettingsFiles(const std::vector<std::string>& relative_paths) {
  for (const std::string& path : relative_paths) {
    if (path == "secrets.enc" || path == "services.json") {
      return true;
    }
  }
  return false;
}

std::vector<std::string> ListProfileEntries(const std::string& profile_dir) {
  std::vector<std::string> out;
  (void)ListInto(std::filesystem::path(profile_dir), out, "", true);
  return out;
}

bool ProfileDirHasAccountFiles(const std::string& profile_dir) {
  if (profile_dir.empty()) {
    return true;
  }
  std::vector<std::string> entries;
  return !ListInto(std::filesystem::path(profile_dir), entries, "", true) || ProfileHasAccountFiles(entries);
}

} // namespace pp::dude::storage
