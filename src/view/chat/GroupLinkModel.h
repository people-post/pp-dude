#pragma once

#include "view/QrDisplay.h"

#include <ui/base/Types.h>

#include <functional>
#include <utility>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** What the invite link sheet binds ("group_link" data model). */
struct GroupLinkView {
  bool loading = false;
  /** `pp://join/…`, selectable; empty while loading or when it failed. */
  ui::String text;
  /** The link's QR code (QrSvgContent), for `data-rml`. */
  ui::String qr_svg_rml;
  /** The code's side as CSS ("320dp"), bound to its width and height. */
  ui::String qr_size = "200dp";
  ui::String expiry;
  ui::String error;
  bool can_revoke = false;
};

/** The sheet's buttons. */
struct GroupLinkActions {
  std::function<void()> copy;
  std::function<void()> revoke;
};

/** The "group_link" data model: the "Invite link…" sheet. UI thread. */
class GroupLinkModel {
public:
  explicit GroupLinkModel(GroupLinkActions actions) : actions_(std::move(actions)) {}

  bool Register(ui::Context* context);
  GroupLinkView& state() { return view_; }
  const GroupLinkView& state() const { return view_; }
  void Dirty();
  /** The code's size for the window now. */
  QrDisplay QrSide(bool compact) const;

private:
  GroupLinkActions actions_;
  ui::Context* context_ = nullptr;
  GroupLinkView view_;
};

} // namespace pp::dude::view
