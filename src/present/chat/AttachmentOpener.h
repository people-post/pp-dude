#pragma once

#include "common/Module.h"
#include "messaging/types/TranscriptViews.h"
#include "platform/PlatformShare.h"
#include "present/AttachmentExit.h"
#include "present/AttachmentRead.h"
#include "present/chat/PhotoPreview.h"
#include "present/types/Names.h"
#include "view/shell/ShellFeedbackPorts.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <ui/base/Types.h>

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace pp::dude::present {

/** What opening, saving and sharing a chat's attachments needs from the chat screen (ChatController). UI thread. */
class AttachmentOpenerHost {
public:
  virtual ~AttachmentOpenerHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  virtual bool MessagingIsReady() const = 0;
  virtual const std::string& ActiveThreadId() const = 0;
  /** The open chat's rows are built again. */
  virtual void SyncDisplayFromThread() = 0;
  virtual void ShowConfirm(const std::string& title, const std::string& message, std::function<void(bool)> on_result,
                           bool destructive = false) = 0;
  /** An AI question's picture in an AI chat: its stored copy opened in the system viewer (false: not one). */
  virtual bool OpenerOpensAiPicture(const std::string& message_id) = 0;
  /** Sound attachments play in the app on this platform (VoicePlayback::PlaysFiles). */
  virtual bool OpenerPlaysSoundFiles() const = 0;
  /** "Open in another app" has said once what it means (a profile preference), and remembering that it has. */
  virtual bool OpenerElsewhereNoteSeen() const = 0;
  virtual void OpenerMarkElsewhereNoteSeen() = 0;
};

/** The document pages a file read in the app opens on (DocumentPages, the app's). UI thread. */
struct DocumentPagePorts {
  /** DocumentPages::OpenRead. */
  std::function<void(ReadDocument document)> open;
  /** DocumentPages::DropAttachmentPages: the lock, a sign-out, a profile switch (projects/in-app-reader IR008). */
  std::function<void()> drop_attachment_pages;
};

/**
 * A chat's attachments, opened, read, saved or shared (DEV/PLAN-received-file-save-as.md): what a tap does
 * (AttachmentExit decides with the row as it was drawn), the open of a message's file off the UI thread (once per
 * message at a time), a picture's spinner until the system viewer opens, a text, Markdown or PDF file read on a
 * document page (AttachmentReadFlow, projects/in-app-reader), the desktop "Save as" and the phones' "Share…" (their
 * own flows). Remembers how the open chat's attachment rows were last drawn.
 *
 * UI thread.
 */
class AttachmentOpener : public Module {
public:
  /**
   * `feedback`: ChatController's shell feedback ports (the picture spinner's mount); `documents`: the document pages a
   * read opens on. Both read when used.
   */
  AttachmentOpener(AttachmentOpenerHost& host, const ShellFeedbackPorts& feedback, const DocumentPagePorts& documents);

  /**
   * A tap on a picture (or its placeholder): a spinner now, then the system viewer with the full picture (found from
   * the message, never the bubble's preview); its own share / save are the way out.
   */
  void OpenPicture(const std::string& message_id);
  /** Opens a message's attachment in the system viewer (decrypted on a worker; a second tap waits for the first). */
  void Open(const std::string& message_id);
  /**
   * A tap on an attachment card (open_attachment), as AttachmentExit decides: a text, Markdown or PDF file is read in
   * the app (Read), a computer saves another file (the save dialog), everything else opens as before (Open).
   */
  void Tap(const std::string& message_id);
  /** Reads the open chat's message's file on a document page (AttachmentReadFlow; a second tap waits for the first). */
  void Read(const std::string& message_id);
  /**
   * A read file's "Open in another app" (IR002): the system viewer, as Open; the first time, a question says what it
   * means (the other app gets a copy it can keep).
   */
  void OpenElsewhere(const DocumentSource& source);
  /** The lock, a sign-out, a profile switch: reads under way open nothing (IR008). */
  void ForgetReads() { read_flow_->Forget(); }
  /** Desktop "Save as…" of a received attachment. */
  void SaveAs(const std::string& message_id);
  /** Phones' "Share…" of a received attachment, anchored at `position`. */
  void Share(const std::string& message_id, ui::Vector2i position);

  /** The open chat's attachment row `message_id` as it was last drawn (none: not drawn, or another chat). */
  std::optional<DrawnAttachment> DrawnOf(const std::string& message_id) const;
  /** The chat view of `thread_id` is built again: the drawn rows are remembered afresh (another chat drops a save
   *  dialog that never answered). */
  void BeginDrawing(const std::string& thread_id);
  /** Remembers how `message`'s attachment row is drawn now (`view`), for a later tap or menu. */
  void Remember(const ThreadMessage& message, const TranscriptAttachmentView& view, bool voice_bubbles,
                int voice_max_seconds);

private:
  /** One message's attachment as a draw would describe it, looked up now (UI thread, one read); none: not one. */
  std::optional<DrawnAttachment> LookUp(const std::string& message_id);
  /** Open, for a message of chat `thread_id` (a read page's chat may not be the open one). */
  void OpenIn(const std::string& thread_id, const std::string& message_id);

  AttachmentOpenerHost& host_;
  const ShellFeedbackPorts& feedback_;
  const DocumentPagePorts& documents_;
  /** Attachments being opened right now (an Open decrypts on a worker; a second tap waits for the first). */
  std::unordered_set<std::string> opening_message_ids_;
  /**
   * The open chat's attachment rows as the chat view last drew them (kind, downloaded, the name to offer): a tap or a
   * menu decides with them on the UI thread, nothing decrypted or read from the store. Emptied for another chat.
   */
  std::unordered_map<std::string, DrawnAttachment> drawn_attachments_;
  std::string drawn_attachments_thread_;
  /** Desktop "Save as" (one at a time): its own state, apart from opening_message_ids_ (neither stops the other). */
  std::unique_ptr<AttachmentSaveFlow> save_flow_;
  /** Phones' "Share…" of a received attachment (the system share sheet); nothing is deleted after it. */
  std::unique_ptr<AttachmentShareFlow> share_flow_;
  /** A text, Markdown or PDF file read on a document page (projects/in-app-reader). */
  std::unique_ptr<AttachmentReadFlow> read_flow_;
  /** The system share sheet for a file (PlatformShareFile by default, set in the constructor). */
  std::function<bool(const std::string& path, const std::string& mime, ShareAnchor anchor)> share_file_;
  PhotoPreviewTracker photo_preview_;
};

} // namespace pp::dude::present
