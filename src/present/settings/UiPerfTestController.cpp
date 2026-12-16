#include "delivery/types/MessagingLimits.h"
#include "view/ViewSystem.h"
#include "present/settings/UiPerfTestController.h"

#include "present/types/Names.h"
#include "platform/AssetIO.h"
#include "platform/IAssetLocator.h"
#include "platform/MobileWindowSizing.h"
#include "core/product/DevTools.h"
#include "view/ViewCatalog.h"

#include <atomic>
#include <cstdio>
#include <string>

namespace pp::dude::present {
namespace {

std::atomic<bool> g_open_at_startup{false};
std::atomic<bool> g_stress_at_startup{false};

/** Gaps above this are the app being backgrounded / suspended, not a slow frame. With the animation on
 * (or while scrolling) frames are continuous, so every shorter gap is a real frame time. */
constexpr double kIdleGapMs = 30000.0;

} // namespace

UiPerfTestController::UiPerfTestController()
    : model_(::pp::dude::view::UiPerfActions{
          .toggle_bars = [this]() { ToggleBars(); },
          .toggle_anim = [this]() { ToggleAnim(); },
          .toggle_stress = [this]() { ToggleStress(); },
          .close = [this]() { Close(); },
      }) {
  redirectLogger("Ui.PerfTest");
}

void UiPerfTestController::RequestOpenAtStartup(bool stress) {
  g_open_at_startup.store(true);
  g_stress_at_startup.store(stress);
}

bool UiPerfTestController::OpenAtStartupRequested() {
  return kDevToolsBuild && g_open_at_startup.load();
}

void UiPerfTestController::BindShellNavigation(ShellNavigationPorts ports) {
  shell_navigation_ = std::move(ports);
}

bool UiPerfTestController::RegisterModel(ui::Context* context) {
  return model_.Register(context);
}

void UiPerfTestController::BuildRows() {
  const int count = RowCount();
  auto& rows = view().rows;
  if (static_cast<int>(rows.size()) == count) {
    return;
  }
  rows.clear();
  rows.reserve(count);
  for (int i = 0; i < count; ++i) {
    ::pp::dude::view::UiPerfRow row;
    row.mine = (i % 3) == 2;
    const std::string n = std::to_string(i + 1);
    row.line1 = ("#" + n + " 会议改到下午三点 moved to 3 pm").c_str();
    row.line2 = "好的，我会发给大家 Sounds good";
    rows.push_back(std::move(row));
  }
}

void UiPerfTestController::Open() {
  if (open_ || !kDevToolsBuild || !shell_navigation_.push_transient) {
    return;
  }
  view().stress = g_stress_at_startup.exchange(false);
  BuildRows();
  view().bars_translucent = true;
  view().anim_on = true;
  refresh_hz_ = PrimaryDisplayRefreshHz();
  stats_.Reset();
  have_prev_present_ = false;
  const auto now = std::chrono::steady_clock::now();
  window_start_ = now;
  last_overlay_ = now;
  view().stats_live = ViewText("dev.perf.waiting").c_str();
  view().stats_last = "";
  open_ = true;
  model_.DirtyAll();

  PaneSpec spec;
  spec.key = "ui_perf_test";
  shell_navigation_.push_transient(spec);
}

void UiPerfTestController::OnMounted() {
  const std::string css = ViewCatalog::LoadFile(IAssetLocator::Instance().Resolve("themes/ui_perf_test.rcss"));
  if (css.empty()) {
    log().warning << "themes/ui_perf_test.rcss missing or empty";
    return;
  }
  model_.InjectStylesheet(css);
}

void UiPerfTestController::Close() {
  if (shell_navigation_.pop_transient) {
    shell_navigation_.pop_transient(); // ShellHost then calls OnClosed()
  }
}

void UiPerfTestController::OnClosed() {
  if (!open_) {
    return;
  }
  FlushWindow();
  open_ = false;
}

void UiPerfTestController::OnFrame(std::chrono::steady_clock::time_point presented) {
  if (!open_) {
    return;
  }
  if (have_prev_present_) {
    const double ms = std::chrono::duration<double, std::milli>(presented - prev_present_).count();
    if (ms < kIdleGapMs) {
      stats_.Add(ms);
    }
  }
  prev_present_ = presented;
  have_prev_present_ = true;

  if (presented - window_start_ >= kWindow) {
    FlushWindow();
  } else if (presented - last_overlay_ >= std::chrono::seconds(1)) {
    last_overlay_ = presented;
    UpdateOverlay(stats_.Summarize());
  }
}

std::string UiPerfTestController::FormatLogLine(const FrameTimeSummary& s, double refresh_hz, bool translucent,
                                                bool anim_on, int rows) {
  char buf[256];
  std::snprintf(buf, sizeof(buf),
                "ui.perftest frames=%zu avg_fps=%.1f p99_ms=%.1f max_ms=%.1f over50=%zu refresh_hz=%.0f bars=%s "
                "anim=%s rows=%d",
                s.frames, s.avg_fps, s.p99_ms, s.max_ms, s.over50, refresh_hz, translucent ? "translucent" : "opaque",
                anim_on ? "on" : "off", rows);
  return buf;
}

std::string UiPerfTestController::FormatOverlay(const FrameTimeSummary& s, double refresh_hz) {
  char buf[200];
  std::snprintf(buf, sizeof(buf), "%.1f fps  p99 %.1f ms  max %.1f ms  >50ms: %zu  (%zu frames, %.0f Hz)", s.avg_fps,
                s.p99_ms, s.max_ms, s.over50, s.frames, refresh_hz);
  return buf;
}

void UiPerfTestController::UpdateOverlay(const FrameTimeSummary& live) {
  view().stats_live = FormatOverlay(live, refresh_hz_).c_str();
  model_.Dirty("stats_live");
}

void UiPerfTestController::FlushWindow() {
  const FrameTimeSummary s = stats_.Summarize();
  if (s.frames > 0) {
    log().info << FormatLogLine(s, refresh_hz_, view().bars_translucent, view().anim_on, RowCount());
    // Pass rule (DEV/PLAN-ui-refresh-impl.md batch 0): avg >= 90% of the refresh rate, p99 <= 33 ms, no frame > 50 ms.
    const bool pass = refresh_hz_ > 0.0 && s.avg_fps >= 0.9 * refresh_hz_ && s.p99_ms <= 33.0 && s.over50 == 0;
    view().stats_last = ((pass ? "PASS  " : "FAIL  ") + FormatOverlay(s, refresh_hz_)).c_str();
    view().stats_live = "";
    model_.Dirty("stats_last");
    model_.Dirty("stats_live");
  }
  stats_.Reset();
  window_start_ = std::chrono::steady_clock::now();
  last_overlay_ = window_start_;
}

void UiPerfTestController::ToggleBars() {
  FlushWindow(); // keep each logged window to one setting
  view().bars_translucent = !view().bars_translucent;
  model_.Dirty("bars_translucent");
}

void UiPerfTestController::ToggleAnim() {
  FlushWindow();
  view().anim_on = !view().anim_on;
  model_.Dirty("anim_on");
}

int UiPerfTestController::RowCount() const {
  return view().stress ? kStressRowCount : static_cast<int>(kMaxMessagesDomWindow);
}

void UiPerfTestController::ToggleStress() {
  FlushWindow();
  view().stress = !view().stress;
  BuildRows();
  model_.Dirty("stress");
  model_.Dirty("rows");
}

} // namespace pp::dude::present
