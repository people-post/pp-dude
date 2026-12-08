#pragma once

#include "gui/shell/MascotPackFile.h"

#include "common/Error.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "common/PbrCompat.h"

namespace pbr {

/**
 * The signing authority a cache folder belongs to: the first 16 hex digits (lowercase) of BLAKE2b-256 over the root
 * keys (standard base64 as compiled, kMascotRootKeysB64), sorted, each once, each followed by "\n". The same roots in
 * any order give the same id; empty slots are left out; no root at all gives "" (no authority, so no cache).
 */
std::string MascotPackAuthority(const std::vector<std::string>& root_keys_b64);

/**
 * The downloaded look pack on disk: `{data_dir}/mascot/<authority>/` (docs/contracts/DATA_LAYOUT.md), the device's, in
 * no profile, one folder per signing authority (MascotPackAuthority of the build's roots): a pack is the same pack
 * whichever source carried it, so where it came from (or which backend is selected) does not split the cache. A build
 * whose roots changed reads only its own folder. No roots (today's builds): no folder, nothing is read or written.
 *
 *   keys.json        the key list as fetched (its root signature checked again at every load)  written by the fetch
 *   current.json     {"version": V}                                 the newest pack stored  written by the fetch
 *   attempt.json     {"last_attempt_unix": T}                       the last fetch          written by the fetch
 *   guard.json       {"armed": V, "unclean_version": V, "unclean_runs": n}  the crash guard   UI thread
 *   blacklist.json   {"versions": [V, …]}                           versions that crashed   UI thread
 *   <V>/pack.json    the signed file as fetched
 *   <V>/<look>-<layer>.svg, <V>/<look>-icon.svg   its pictures, named by the app (never by the pack)
 *
 * A pack is stored whole or not at all: written into `tmp-…/`, renamed to `<V>/`, then current.json replaced
 * atomically; only the new version and the one in use (`keep`) are kept. Loading reads `<V>/pack.json` again through every
 * check (the signature, the build's minimum, the rules) and compares each picture file with it: anything missing or
 * changed refuses the whole pack. Files are joined to the folder only when loaded (an iOS container moves on update).
 */
class MascotPackCache {
public:
  /** `data_dir`: the app's data root; `root_keys_b64`: the roots the files are checked against (none: no cache). */
  MascotPackCache(const std::string& data_dir, std::vector<std::string> root_keys_b64);

  const std::string& Root() const { return root_; }

  /** The version in current.json (0: none or unreadable). */
  int64_t CurrentVersion() const;
  /**
   * Stores a checked pack (`file` as fetched, `content` its reading) as the current one, replacing a stored copy of
   * the same version (a damaged one). Every other version folder goes except `keep` (the version in use: its pictures
   * are drawn now). Worker.
   */
  Roe<void> Store(std::string_view file, const MascotPackContent& content, int64_t keep) const;
  /**
   * Reads the current pack back: the stored key list through the roots, then the pack through `check` with that list
   * (min_version: the build's), then its files; files_dir set.
   */
  MascotPackRead Load(MascotPackCheck check) const;

  /** The stored key list, checked against the roots again (nullopt: none, or it no longer verifies). */
  std::optional<MascotKeyList> LoadKeys() const;
  /** Stores a checked key list file as it was fetched. Worker. */
  Roe<void> StoreKeys(std::string_view file) const;

  /** When a fetch was last tried (Unix seconds; nullopt: never). */
  std::optional<int64_t> LastAttemptUnix() const;
  Roe<void> SetLastAttemptUnix(int64_t unix_seconds) const;

  /**
   * The crash guard: `armed` the version being applied or first drawn (nullopt: not armed); `unclean_runs` how many
   * runs in a row ended with `unclean_version` armed (MascotPackController blacklists it at two).
   */
  struct Guard {
    std::optional<int64_t> armed;
    int64_t unclean_version = 0;
    int unclean_runs = 0;
  };
  Guard ReadGuard() const;
  void WriteGuard(const Guard& guard) const;

  /** Versions that crashed this device: never applied or taken again. */
  std::set<int64_t> Blacklist() const;
  void AddToBlacklist(int64_t version) const;

private:
  std::vector<std::string> roots_;
  std::string root_;
};

} // namespace pbr
