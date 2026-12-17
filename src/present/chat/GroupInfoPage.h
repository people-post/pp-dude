#pragma once

#include "present/ChatPresenter.h"
#include "view/ShellTypes.h"
#include "view/chat/GroupInfoModel.h"

#include <chrono>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

using GroupInfoMemberRow = ::pp::dude::view::GroupInfoMemberRow;
using GroupInfoLinkRow = ::pp::dude::view::GroupInfoLinkRow;
using GroupInfoView = ::pp::dude::view::GroupInfoView;

/** What the page needs from the chat screen (ChatController); every action is an existing one. UI thread. */
class GroupInfoPageHost {
public:
  virtual ~GroupInfoPageHost() = default;
  /** The page is a phone surface; the desktop keeps the header's small menu. */
  virtual bool GroupInfoCompact() const = 0;
  virtual GroupInfoScreen GroupInfoRead(const std::string& thread_id) = 0;
  /** Pushes the page over the chat; returns its page id. */
  virtual int GroupInfoPushPage(const PaneSpec& spec) = 0;
  /** Pops the page and whatever was pushed over it. */
  virtual void GroupInfoClosePage(int page_id) = 0;
  /** The page is still pushed (its back, a swipe or leaving for another chat pops it without telling anyone). */
  virtual bool GroupInfoPageOpen(int page_id) const = 0;
  /** The page is on the shown tab's stack: another tab keeps it, and the chat under it, while that tab is left. */
  virtual bool GroupInfoPageShown(int page_id) const = 0;
  /** Voice / video: the chat's own call button (joins the call that goes on, else the member picker). */
  virtual void GroupInfoCall(const std::string& thread_id, bool video) = 0;
  /** Mute: 8 hours / 1 week / Always, and Unmute when `muted`, as an action sheet. */
  virtual void GroupInfoMute(const std::string& thread_id, bool muted) = 0;
  virtual void GroupInfoRename(const std::string& thread_id, bool for_everyone) = 0;
  virtual void GroupInfoRestoreName(const std::string& thread_id) = 0;
  virtual void GroupInfoViewAll(const std::string& thread_id) = 0;
  virtual void GroupInfoAddMember(const std::string& thread_id) = 0;
  /** G017, the owner: Everyone (Open) / Admins only (Managed), as an action sheet. */
  virtual void GroupInfoChoosePreset(const std::string& group_id, GroupPreset current) = 0;
  virtual void GroupInfoTapMember(const std::string& thread_id, const std::string& identity) = 0;
  /** Leave: the chat's close flow (an owner hands the group over or dissolves it). */
  virtual void GroupInfoLeave(const std::string& thread_id) = 0;
  virtual void GroupInfoDissolve(const std::string& group_id) = 0;
  /** G021, "Invite link…": the sheet with our link to the group (made when we have none). */
  virtual void GroupInfoInviteLink(const std::string& group_id) = 0;
  /** G021: ask, then revoke a live link of the group. */
  virtual void GroupInfoRevokeLink(const std::string& group_id, const std::string& link_id) = 0;
};

/**
 * The phone's group info page (DEV/PLAN-ui-batch8-group-pages.md 1, mockup 06-GroupInfo): pushed over a group chat from
 * its title, its back returning to the chat. The group's photo and name, voice / video / mute, its name, the first
 * members, Add member (the owner), See all, Leave and (the owner) Dissolve. The rows are ChatPresenter's
 * (GroupInfoScreen); each button runs the action the chat already has. Places it leads to (a member's page, the member
 * list) are pushed over it; tasks (menus, dialogs, the invite link) come up over it as sheets. Either way their back or
 * close comes back here.
 *
 * UI thread.
 */
class GroupInfoPage {
public:
  explicit GroupInfoPage(GroupInfoPageHost& host) : host_(host) {}

  bool Register(ui::Context* context) { return model_.Register(context); }

  /** Pushed over group chat `thread_id` (false: not a phone, or not a group). */
  bool Open(const std::string& thread_id);
  void Close();
  bool IsOpen() const { return page_id_ >= 0; }
  /** The stack bar's title for page `page_id`: the group's name while it is this page. */
  std::string Title(int page_id) const { return page_id >= 0 && page_id == page_id_ ? screen_.title : std::string(); }
  const std::string& ThreadId() const { return thread_id_; }
  /** Reads the group again; dirties the model only when something shows differently. */
  void Refresh();
  /**
   * Per frame: notices the page was popped (its back, a swipe, leaving for a chat), pops it when another chat (or none)
   * is open now, and re-reads the group once a second (members, names and mute change underneath it).
   */
  void Tick(const std::string& active_thread_id, std::chrono::steady_clock::time_point now);

  // --- the page's buttons ---------------------------------------------------------------------------
  void Call(bool video);
  void Mute();
  void Rename();
  void RestoreName();
  void ViewAll();
  void AddMember();
  void ChoosePreset();
  void TapMember(const std::string& identity);
  void Leave();
  void Dissolve();
  void InviteLink();
  void RevokeLink(const std::string& link_id);

  const GroupInfoView& View() const { return model_.state(); }
  const GroupInfoScreen& Screen() const { return screen_; }

private:
  void Apply(const GroupInfoScreen& screen);

  GroupInfoPageHost& host_;
  int page_id_ = -1;
  std::string thread_id_;
  GroupInfoScreen screen_;
  ::pp::dude::view::GroupInfoModel model_{{
      .call = [this](const bool video) { Call(video); },
      .mute = [this] { Mute(); },
      .rename = [this] { Rename(); },
      .restore_name = [this] { RestoreName(); },
      .view_all = [this] { ViewAll(); },
      .add_member = [this] { AddMember(); },
      .choose_preset = [this] { ChoosePreset(); },
      .tap_member = [this](const std::string& identity) { TapMember(identity); },
      .leave = [this] { Leave(); },
      .dissolve = [this] { Dissolve(); },
      .invite_link = [this] { InviteLink(); },
      .revoke_link = [this](const std::string& link_id) { RevokeLink(link_id); },
  }};
  std::chrono::steady_clock::time_point last_read_{};
};

/** What the chat title opens: the group info page (a group chat on a phone), else the small menu. */
enum class ChatHeaderTarget { Menu, GroupInfo };
ChatHeaderTarget ChooseChatHeaderTarget(bool compact, bool group_chat);

} // namespace pp::dude::present
