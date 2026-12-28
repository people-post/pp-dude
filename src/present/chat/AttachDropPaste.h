#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "platform/ui/DropCollector.h"
#include "present/AttachIntake.h"
#include "present/types/Names.h"
#include "view/NameWords.h"
#include "view/chat/ChatScreenState.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace pp::dude::view {
class InputCoordinator;
} // namespace pp::dude::view

namespace pp::dude::present {

/** What files reaching the send preview by a drop or a paste need from the chat screen (ChatController). UI thread. */
class AttachDropPasteHost {
public:
  virtual ~AttachDropPasteHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual const std::string& ActiveThreadId() const = 0;
  /** The composer sends to an AI thread: an open AI thread, or Home. */
  virtual bool InAiComposerContext() const = 0;
  /** One up each time messaging is wired or goes away (a result of another session is dropped). */
  virtual uint64_t MessagingSession() const = 0;
  /** What AttachIntake decides on, read from the chat screen now. */
  virtual AttachState IntakeState() const = 0;
  /** The chat a picked, dropped or pasted file goes to (the open one, or Home's AI thread). */
  virtual std::string IntakeChatId() const = 0;
  /** AttachIntake's last step: the queue and the page for `items` in `thread_id`; false when the page could not open. */
  virtual bool IntakeOpenItems(const std::string& thread_id, std::vector<AttachPlannedItem> items) = 0;
  /** The open chat's pane (the conversation column; the narrow layout's chat page) holds the point (UI coordinates). */
  virtual bool IntakeChatPaneContains(DropUiPoint point) const = 0;
  virtual void IntakeToast(const std::string& text) = 0;
};

/**
 * Files reaching the send preview on a computer (DEV/PLAN-desktop-drop-paste.md): the one intake every entry goes
 * through (the "+" menu's pickers, a drop, a paste; AttachIntake), the hint over the chat while files are dragged, and
 * the paste of a picture from the clipboard with its two triggers. Owns this run's folder of pasted pictures (the one
 * file we write for an attachment) and sweeps other runs' stale ones once.
 *
 * UI thread.
 */
class AttachDropPaste : public Module {
public:
  /** `chat`: the chat screen's state (the open chat's title, an edit in progress), read only. */
  AttachDropPaste(AttachDropPasteHost& host, const ChatScreenState& chat);

  /** `<cache>/pasted`: shared by every running instance, never emptied or deleted from. */
  static std::filesystem::path PastedRoot();
  /** This run's own folder under PastedRoot() (a random id per process): the only place this process writes and deletes. */
  static std::filesystem::path PastedDir();

  /** Shows the hint over the chat with `text`; empty hides it (ShellHost::SetDropHint). */
  void BindDropHint(std::function<void(const std::string& text, const std::optional<NameWords>& words)> set_hint) {
    set_drop_hint_ = std::move(set_hint);
  }
  /**
   * Files dragged onto the window (a computer's native window; DropCollector via the app event hooks).
   * `OnDropHover`: the pointer's place in UI coordinates, or empty = the drag is over (hide the hint). `OnFilesDropped`:
   * the files and where the pointer last was (empty = it never had a place: nothing is taken). Only the open chat's own
   * pane counts; the hint and the drop use the same RefusalFor as the "+" menu.
   */
  void OnDropHover(std::optional<DropUiPoint> point);
  void OnFilesDropped(std::vector<std::string> paths, std::optional<DropUiPoint> position);
  /** Per frame: locked, or the preview page opened under it, the hint goes. */
  void Update();
  /**
   * The one way files reach the send-preview page on a computer: AttachIntake checks the state (RefusalFor), reads the
   * files' facts off the UI thread, checks again, and opens the page with the first PictureSendQueue::kMaxItems that
   * can go. `candidates` are the user's own files unless `owned`.
   */
  void OpenPreview(std::vector<AttachCandidate> candidates, AttachSource source);
  /** Installs both paste triggers (key binding, context-menu interceptor); nothing on a phone. */
  void InstallPasteTriggers(InputCoordinator* input);
  /** A paste is reading the clipboard or writing its picture. */
  bool PasteInFlight() const;
  /** Once per run, after the first unlock: removes other runs' stale folders under PastedRoot() (a crash or a kill
   *  leaves files there). */
  void SweepPastedFilesOnce();

private:
  /**
   * Ctrl/Cmd+V or the menu's Paste in the chat's message box (a computer only): a picture on the clipboard, with no
   * file and no text beside it, goes to the send preview. True = handled (the text paste must not run).
   */
  bool TryPasteAttachment();
  AttachIntakePorts MakeAttachIntakePorts();
  void HideDropHint();

  AttachDropPasteHost& host_;
  const ChatScreenState& chat_;
  /** Made on first use (OpenPreview). */
  std::unique_ptr<AttachIntake> attach_intake_;
  /** Made on first use (TryPasteAttachment). */
  std::unique_ptr<PasteAttach> paste_attach_;
  bool pasted_swept_ = false;
  std::function<void(const std::string& text, const std::optional<NameWords>& words)> set_drop_hint_;
  /** The hint is showing; the preview page was open when it last was set (a page opening under it hides it). */
  bool drop_hint_shown_ = false;
  bool drop_hint_preview_open_ = false;
};

} // namespace pp::dude::present
