#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "messaging/types/TranscriptViews.h"
#include "platform/PlatformShare.h"
#include "present/AttachmentExit.h"
#include "present/AttachmentRead.h"
#include "present/CardFileNote.h"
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
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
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
  /**
   * A card file's text, read from a message's stored copy (empty: too large to be a card): the add question for the
   * person it names, else what it holds. `save` (with `save_label`) is offered beside OK when set.
   */
  virtual void OpenerOfferCardFile(const std::string& text, const std::string& save_label,
                                   std::function<void()> save) = 0;
};

/** What the picture viewer's bar does with the picture it shows (the viewer is the view's). */
struct PictureViewCallbacks {
  /** "Open in another app" (IR002): the once-only question, then the system viewer. */
  std::function<void()> open_elsewhere;
  /** "Share…" at (`x`, `y`); empty where the platform has no file share sheet (no item). */
  std::function<void(int x, int y)> share;
};

/**
 * Where a file read in the app is shown (projects/in-app-reader): the app's document pages (DocumentPages) and its
 * picture viewer. UI thread.
 */
struct ReaderPagePorts {
  /** DocumentPages::OpenRead. */
  std::function<void(ReadDocument document)> open_document;
  /** The picture viewer, opened (or its picture replaced) with `picture`; its bar's items call `callbacks`. */
  std::function<void(ReadPicture picture, PictureViewCallbacks callbacks)> open_picture;
  /**
   * The lock, a sign-out, a profile switch (IR008): every page read from an attachment and the viewer close, and the
   * pixels and blocks they held go (DocumentPages::DropAttachmentPages, the viewer's Close).
   */
  std::function<void()> close_all;
};

/**
 * A chat's attachments, opened, read, saved or shared (DEV/PLAN-received-file-save-as.md): what a tap does
 * (AttachmentExit decides with the row as it was drawn), the open of a message's file off the UI thread (once per
 * message at a time), a picture's spinner until the viewer opens, a text, Markdown, HTML or PDF file read on a
 * document page (AttachmentReadFlow, projects/in-app-reader), the desktop "Save as" and the phones' "Share…" (their
 * own flows). Remembers how the open chat's attachment rows were last drawn.
 *
 * UI thread.
 */
class AttachmentOpener : public Module {
public:
  /**
   * `feedback`: ChatController's shell feedback ports (the picture spinner's mount); `readers`: where a file read in
   * the app is shown. Both read when used.
   */
  AttachmentOpener(AttachmentOpenerHost& host, const ShellFeedbackPorts& feedback, const ReaderPagePorts& readers);

  /**
   * A tap on a picture (or its placeholder): a spinner now, then the in-app viewer with the full picture read from the
   * message's stored copy (never the bubble's preview), decoded on a worker (projects/in-app-reader ir3); another app
   * only from the viewer's "Open in another app". An AI question's picture keeps the system viewer.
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
   * A card file (`.ppcard`): its stored copy is read on a worker (at most kMaxCardFileBytes) and handed to the host
   * (OpenerOfferCardFile), with "Save as…" beside it on a computer. A second tap waits for the first.
   */
  void OpenCardFile(const std::string& message_id);
  /**
   * The open chat's downloaded card file `message_id`, drawn as what it holds (CardFileFace with `person`, in today's words): its
   * stored copy is read once on a worker, and the chat is drawn again once, after the last read under way ends (a window
   * of many card files is one redraw). None while it is read, or when it does not read or names no one and no key (the
   * file card stays). The reads are kept until another chat or the lock.
   */
  std::optional<TranscriptCardFile> CardFileFaceOf(const std::string& message_id, const CardFilePerson& person = {});
  /** Tests: a card file's stored text, read in place of messaging's copy (on the worker CardFileFaceOf reads on). */
  using CardFileRead =
      std::function<std::optional<std::string>(const std::string& thread_id, const std::string& message_id)>;
  void SetCardFileReadForTest(CardFileRead read) { card_read_for_test_ = std::move(read); }
  /**
   * A read file's "Open in another app" (IR002): the system viewer, as Open; the first time, a question says what it
   * means (the other app gets a copy it can keep).
   */
  void OpenElsewhere(const DocumentSource& source);
  /** The lock, a sign-out, a profile switch: reads under way open nothing, and their spinner goes (IR008). */
  void ForgetReads();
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
  /** The picture spinner for `message_id` goes (its read ended, whatever the outcome). */
  void EndPictureSpinner(const std::string& message_id);
  /**
   * A card file's text from message `message_id`'s stored copy (worker): empty when too large to be a card; none when
   * the message or its stored copy does not read.
   */
  std::optional<std::string> ReadCardFileText(const std::string& thread_id, const std::string& message_id);
  /** The card files read for their face are dropped, and a read under way is not kept. */
  void ForgetCardViews();
  /** Open, for a message of chat `thread_id` (a read page's chat may not be the open one). */
  void OpenIn(const std::string& thread_id, const std::string& message_id);

  AttachmentOpenerHost& host_;
  const ShellFeedbackPorts& feedback_;
  const ReaderPagePorts& readers_;
  /** Attachments being opened right now (an Open decrypts on a worker; a second tap waits for the first). */
  std::unordered_set<std::string> opening_message_ids_;
  /**
   * The open chat's attachment rows as the chat view last drew them (kind, downloaded, the name to offer): a tap or a
   * menu decides with them on the UI thread, nothing decrypted or read from the store. Emptied for another chat.
   */
  std::unordered_map<std::string, DrawnAttachment> drawn_attachments_;
  std::string drawn_attachments_thread_;
  /**
   * The open chat's card files read for their face (CardFileFaceOf): what each holds (none: it does not read), and the
   * reads under way. Emptied for another chat and on the lock; `card_reads_epoch_` drops a read that ends after that.
   */
  std::unordered_map<std::string, std::optional<CardView>> card_views_;
  std::unordered_set<std::string> card_reads_;
  uint64_t card_reads_epoch_ = 0;
  CardFileRead card_read_for_test_;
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
