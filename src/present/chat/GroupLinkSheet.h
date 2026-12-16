#pragma once

#include "conversation/types/GroupLinkViews.h"
#include "view/ShellTypes.h"
#include "view/chat/GroupLinkModel.h"

#include "common/Error.h"

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

using GroupLinkView = ::pp::dude::view::GroupLinkView;

/** What the sheet needs from the chat screen. UI thread; the two blocking calls run on a worker and answer here. */
struct GroupLinkSheetPorts {
  std::function<int(const PaneSpec& spec)> push_sheet;
  std::function<void(int layer_id)> close_sheet;
  /** `closed` runs once when the layer is gone, by any path (X, scrim, swipe, a page cleared over it). */
  std::function<void(int layer_id, std::function<void()> closed)> watch_closed;
  /** Our link to the group (ChatPresenter::InviteLinkFor: ours that lives, else a new one). */
  std::function<void(const std::string& group_id, std::function<void(Roe<GroupLinkRow>)> done)> load;
  /** Ask, then revoke (ChatPresenter::RevokeInviteLink); `done(true)` once it is revoked. */
  std::function<void(const std::string& group_id, const std::string& link_id, std::function<void(bool)> done)> revoke;
  std::function<void(const std::string& text)> copied;
  /** The group's rows changed (a link made or revoked): group info reads again. */
  std::function<void()> changed;
  /** The phone layout is on (the code is drawn page-wide there, 200dp on a desktop). */
  std::function<bool()> compact;
};

/**
 * The "Invite link…" sheet (G021): over group info, our link to the group — its text to copy, its QR code to scan,
 * when it expires — and "Revoke link…". Opening it shows our live link, or makes one (7 days). UI thread.
 */
class GroupLinkSheet {
public:
  explicit GroupLinkSheet(GroupLinkSheetPorts ports) : ports_(std::move(ports)) {}

  bool Register(ui::Context* context) { return model_.Register(context); }
  void Open(const std::string& group_id);
  void Close();
  bool IsOpen() const { return layer_id_ >= 0; }
  /** The window changed size (a rotation): the code is redrawn at the size that now fits. */
  void OnViewportResized();

  void Copy();
  void Revoke();

  const GroupLinkView& View() const { return model_.state(); }

private:
  void Show(Roe<GroupLinkRow> link);
  /** Full screen brightness while the code is on screen (QrBrightness). */
  void SyncBrightness();

  GroupLinkSheetPorts ports_;
  int layer_id_ = -1;
  std::string group_id_;
  std::string link_id_;
  std::string text_;
  /** Bumped per Open: an answer for an earlier opening is dropped. */
  uint64_t opening_ = 0;
  ::pp::dude::view::GroupLinkModel model_{{
      .copy = [this] { Copy(); },
      .revoke = [this] { Revoke(); },
  }};
};

} // namespace pp::dude::present
