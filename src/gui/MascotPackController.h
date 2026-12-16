#pragma once

#include "view/shell/MascotPack.h"
#include "gui/shell/MascotPackCache.h"
#include "gui/shell/MascotPackFile.h"

#include "common/Module.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "common/PbrCompat.h"

namespace pbr {

/** What a source answered: the file's bytes as it holds them, or none (it has none now, or did not answer: `error`). */
struct MascotPackFetch {
  std::optional<std::string> body;
  std::string error;
};

/**
 * One place the signed files can be had from (docs/contracts/MASCOT_PACKS.md § Sources). It answers "the newest key
 * list" and "the current pack" over its own transport; what it answers is only bytes, verified by the controller like
 * any other. The controller knows a source by its name (the log) and never sees an address. Both run on a worker.
 * Today the home provider's HTTP address is the one source (MascotPackHttpSource, built by the app).
 */
struct MascotPackSource {
  std::string name;
  std::function<MascotPackFetch()> newest_key_list;
  std::function<MascotPackFetch()> current_pack;
};

/**
 * Downloaded looks for the mascot (docs/contracts/MASCOT_PACKS.md § Client behaviour): from its sources, at most once a
 * day (with a random delay, so no fixed daily rhythm), first the signed key list, then the signed pack, each from the
 * first source (in order) whose answer verifies; both kept in `{data_dir}/mascot/<authority>/` (MascotPackCache: the
 * folder of the root set that signs them, not of whichever source carried them). The pack becomes the looks in use (SetActiveMascotPack)
 * at start-up, or when the app comes back to the front with something new stored and no act playing; what a fetch gets
 * while the app runs is only stored. A pack that no longer verifies at that point (its key revoked or expired) gives
 * the built-in looks back. Never a notice, badge or prompt about a new look (new looks are a surprise).
 *
 * The crash guard: armed from applying a pack to the first frame drawn after it, and from a pack look's first drawing
 * in a run to the next frame (the shell also draws every picture of a pack, its Settings icons included, once in the
 * frame after it is applied); a normal move to the background or quit clears it. A start that finds it armed counts an
 * unclean run for that version; two in a row blacklist it (never applied or taken again on this device, a `mascot.pack`
 * Diag line). Style rules the engine refuses blacklist the version at once. UI thread, except the fetch port.
 */
class MascotPackController : public Module {
public:
  struct Ports {
    /** The app's data root (the cache is under it). */
    std::string data_dir;
    /** Where the files are asked for, in order. None: never fetch (the UI demo, a backend without the service). */
    std::vector<MascotPackSource> sources;
    /** The AI Home's act plays now: something new waits. */
    std::function<bool()> act_playing;
    /** The root keys (MascotRootKeys(); tests their own). None: no cache, nothing is fetched, read or taken. */
    std::vector<std::string> root_keys = MascotRootKeys();
  };

  static constexpr int64_t kFetchIntervalSeconds = 24 * 60 * 60;
  /** A random 0..this added to each run's interval and the first fetch's delay (seconds). */
  static constexpr int64_t kFetchJitterSeconds = 3 * 60 * 60;
  static constexpr int64_t kFirstFetchDelayMs = 30 * 1000;

  MascotPackController();
  ~MascotPackController() override;
  MascotPackController(const MascotPackController&) = delete;
  MascotPackController& operator=(const MascotPackController&) = delete;

  /** Reads the crash guard, then loads the cached pack (a worker) and applies it. Once, before the first frame. */
  void Start(Ports ports);
  /**
   * A local pack instead (MascotPackPreviewPath: developer / tester / test / UI-demo builds only): the file at `path`
   * (a pack the tool built, signed or not; no signature or key list is checked, every other rule is), its pictures
   * written to `{data_dir}/mascot-preview/`, applied at once. Nothing is fetched, cached or guarded. False (and the
   * built-in looks) when there is no data folder, the file is missing or breaks a rule; the reason goes to the log.
   */
  bool StartPreview(Ports ports, const std::string& path);
  /** The first frame was drawn: the first fetch a little later, if the day's interval has passed. */
  void OnFirstPresent();
  /** Back in front: a fetch if the interval has passed; what was stored meanwhile is applied (no act playing). */
  void OnForeground();
  /** The app went to the background, or quits normally: a clean end, the guard is cleared. */
  void OnBackground();
  /** A frame was drawn: the guard armed for an apply or a first drawing is cleared. */
  void OnFramePresented();
  /** The engine refused the applied pack's style rules (ShellHost): that version is blacklisted. */
  void OnEngineRefused();

  /** Fetches now (a worker); false when one is in flight or fetching is off. Tests and the schedule. */
  bool FetchAsync();
  /** Whether this run's interval (a day plus its jitter) has passed since the last try (or the clock went back). */
  bool FetchDue() const;
  /** A load or a fetch is in flight. */
  bool Busy() const { return loading_ || fetching_; }
  /** The pack in use (0: the built-in looks). */
  int64_t AppliedVersion() const { return applied_version_; }
  /** Something stored since the last load (a pack or a key list): the next return to the front loads again. */
  bool PendingLoad() const { return pending_load_; }
  /** The guard is armed now. */
  bool GuardArmed() const { return armed_; }
  /** Tests: the clock (Unix seconds), and this run's jitter (seconds) instead of a random one. */
  void SetClock(std::function<int64_t()> now_unix) { now_unix_ = std::move(now_unix); }
  void SetJitterForTest(int64_t seconds) { jitter_s_ = seconds; }

private:
  MascotPackCheck Check() const;
  void LoadAsync();
  void Apply(const MascotPackContent& content);
  void OnLookDrawn(const MascotPackLook& look);
  void Arm();
  void Disarm();
  void Blacklist(int64_t version, const char* what);
  int64_t NowUnix() const;
  bool FetchEnabled() const { return !ports_.sources.empty() && cache_ && !cache_->Root().empty(); }

  Ports ports_;
  std::unique_ptr<MascotPackCache> cache_;
  MascotPackCache::Guard guard_;
  std::set<int64_t> blacklist_;
  std::optional<int64_t> last_attempt_unix_;
  int64_t applied_version_ = 0;
  int64_t jitter_s_ = 0;
  bool started_ = false;
  bool first_present_ = false;
  bool loading_ = false;
  bool fetching_ = false;
  bool armed_ = false;
  bool pending_load_ = false;
  /** "<version>:<look>" drawn this run (each arms the guard once). */
  std::set<std::string> drawn_;
  std::function<int64_t()> now_unix_;
  std::shared_ptr<MascotPackController*> alive_ = std::make_shared<MascotPackController*>(this);
};

} // namespace pbr
