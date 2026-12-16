#pragma once

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include <vector>

namespace ui {
class Context;
}

namespace pp::dude::view {

/** One bubble in the engine test page's list. */
struct UiPerfRow {
  ui::String line1;
  ui::String line2;
  bool mine = false;
};

/** What the engine test page binds ("ui_perf" data model). */
struct UiPerfView {
  std::vector<UiPerfRow> rows;
  bool bars_translucent = true;
  bool anim_on = true;
  bool stress = false;
  ui::String stats_live;
  ui::String stats_last;
};

/** The page's switches and its close button. */
struct UiPerfActions {
  std::function<void()> toggle_bars;
  std::function<void()> toggle_anim;
  std::function<void()> toggle_stress;
  std::function<void()> close;
};

/** The "ui_perf" data model: the developer-only engine test page (assets/views/ui_perf_test.rml). UI thread. */
class UiPerfModel {
public:
  explicit UiPerfModel(UiPerfActions actions) : actions_(std::move(actions)) {}

  bool Register(ui::Context* context);
  UiPerfView& state() { return view_; }
  const UiPerfView& state() const { return view_; }
  void DirtyAll();
  /** Marks one bound field changed ("rows", "stress", "stats_live", ...). */
  void Dirty(const char* field);

  /** The page's markup is in the document: adds its stylesheet under the "ui_perf_test" tag. */
  bool InjectStylesheet(const std::string& rcss);

private:
  UiPerfActions actions_;
  ui::Context* context_ = nullptr;
  UiPerfView view_;
};

} // namespace pp::dude::view
