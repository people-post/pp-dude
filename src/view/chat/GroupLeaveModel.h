#pragma once

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** One person the owner may hand the group to, as the RML binds it. */
struct GroupLeaveRow {
  ui::String identity;
  ui::String name;
  ui::String letter;
  int tone = 0;
};

/** What the sheet binds ("group_leave" data model). */
struct GroupLeaveView {
  /** Nobody can take over now: the sheet says so and offers only Dissolve. */
  bool empty = false;
  std::vector<GroupLeaveRow> rows;
  /** Only one past owner may take the group over: why (beside them, or in place of the "nobody" note). Empty: none. */
  ui::String note;
};

/** The sheet's buttons. */
struct GroupLeaveActions {
  std::function<void(const std::string& identity)> pick;
  std::function<void()> dissolve;
};

/** The "group_leave" data model: the owner's "Choose a new owner" sheet. UI thread. */
class GroupLeaveModel {
public:
  explicit GroupLeaveModel(GroupLeaveActions actions) : actions_(std::move(actions)) {}

  bool Register(ui::Context* context);
  GroupLeaveView& state() { return view_; }
  const GroupLeaveView& state() const { return view_; }
  void DirtyAll();

private:
  GroupLeaveActions actions_;
  ui::Context* context_ = nullptr;
  GroupLeaveView view_;
};

} // namespace pp::dude::view
