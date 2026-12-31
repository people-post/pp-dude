#pragma once

#include "messaging/TranscriptAssembly.h"
#include "view/ChatWidgetTypes.h"
#include "messaging/GroupMentions.h"
#include "messaging/types/TranscriptViews.h"
#include "present/CardFileNote.h"
#include "present/PendingUpload.h"
#include "view/chat/TranscriptMarkup.h"

#include <functional>
#include <optional>
#include <unordered_set>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** The words for the node relay that carried a message ("Via your node": ChatPresenter::ViaNodeLabels); "" for none. */
using ViaNodeLabel = std::function<std::string(const ThreadMessage& message)>;

/**
 * Long texts fold behind Show more (view/chat/TextFold.h): `on` in the chat view of a chat with people, where
 * toggle_fold is bound (an AI thread's answers and the rows read for the AI stay whole); `expanded` names the messages
 * shown whole (MessageFolds). Off: every text is drawn whole.
 */
struct TextFolding {
  bool on = false;
  std::function<bool(const std::string& message_id)> expanded;
};

/**
 * Card files (`.ppcard`) the app has read (AttachmentOpener::CardFileFaceOf): `face` gives a downloaded one's face,
 * drawn as what it holds, a known person's with their colour and photo (`person`, from the transcript's facts); none
 * (not read yet, or it does not read): the file card. Unset: every card file is a file card.
 */
struct CardFileFaces {
  std::function<std::optional<TranscriptCardFile>(const std::string& message_id, const CardFilePerson& person)> face;
};

/**
 * A transcript's rows as the chat view binds them: each entry mapped to its plain row (view/chat/TranscriptMarkup.h),
 * which the view draws as its bubble / card / system line, with its asked question, reaction chips and badges. `facts` names senders, words control
 * lines and says what an attachment card can show. `mentions`: a group's roster, against which the
 * messages' mention / `@everyone` spans are highlighted (G015); none (a direct chat): they show as plain text.
 * `via_node`: a message a node relay carried says so before its time, after the route icon (unset: none says it).
 * `folding`: whether a long text folds, and which are shown whole. `card_files`: the card files read so far.
 */
std::vector<MessageDisplayRow> RenderTranscript(const std::vector<TranscriptRow>& entries, const TranscriptFacts& facts,
                                                const std::optional<MentionRoster>& mentions = std::nullopt,
                                                const ViaNodeLabel& via_node = {}, const TextFolding& folding = {},
                                                const CardFileFaces& card_files = {});

/**
 * The text bubble `message` is drawn as (its reply's own words, with the links and the mentions `mentions` allows), as
 * RenderTranscript builds it; none when the message is drawn as something else (a card, a system line, prebuilt RML).
 */
std::optional<TranscriptTextBubble> TextBubbleFor(const ThreadMessage& message,
                                                  const std::optional<MentionRoster>& mentions);

/**
 * A message's time as a bubble or the meta line shows it, with "Edited" before it when the message was edited
 * (DEV/PLAN-message-edit.md); `time_label` alone otherwise ("" stays "" unless edited).
 */
std::string EditedTimeLabel(const ThreadMessage& message, const std::string& time_label);

/**
 * A chat picture's clip box (ChatPictureClipRml) for an attachment's view: its preview at `view.local_path`, or, with
 * `view.picture_placeholder`, the placeholder of the picture's size (`view.image_width` x `image_height`).
 */
std::string PictureBubbleClipRml(const std::string& message_id, const std::string& hash_hex,
                                 const TranscriptAttachmentView& view);
/** What a not-ready card shows for `state`: its ring, its Download button or its failed line; none for a state no
 *  not-ready card shows (Ready, TooLarge). */
std::optional<AttachmentFetch> NotReadyCardFetch(AttachmentDownloadState state);
struct ReadyPreviews {
  bool changed = false;    // some picture clips were replaced in their rows
  bool redraw_all = false; // a row must be built again (its card changes: a file card now)
};
/**
 * Previews made (or that cannot be made: `failed`) for the bytes `ready` (hex): each row showing one's placeholder
 * gets only its picture clip replaced (ReplacePictureClip) with what `view_of(message id)` says now; a failed one, a
 * message not found (nullopt) or a view with no picture asks for `redraw_all`; a view that is a placeholder again (a
 * lock meanwhile) is left as it is. Other rows are not touched.
 */
ReadyPreviews ApplyReadyPreviews(
    std::vector<MessageDisplayRow>& rows, const std::vector<std::string>& ready,
    const std::unordered_set<std::string>& failed,
    const std::function<std::optional<TranscriptAttachmentView>(const std::string& message_id)>& view_of);
/**
 * The picture being sent, drawn as our picture bubble while it uploads (DEV/PLAN-picture-upload-bubble.md): the same
 * card and clip box as the sent picture (FitPictureInBubble of `upload.pixels`), its thumbnail or a grey placeholder of
 * that size, and a 48dp dark disc in the middle — uploading: the ring fills with the percent, a ✕ cancels
 * (cancel_attachment_send), the percent under it; cancelling: it only spins; failed: it retries
 * (retry_attachment_send) and a ✕ in the top-right corner (a 44dp target) gives the picture up
 * (discard_attachment_send). No send mark, no other row event. A video (kind Video) draws the sent video's card and
 * frame instead: its poster, or the bare 200 x 112dp frame when there is none, the size line under it.
 */
std::string PendingPictureRml(const PendingUpload& upload);

/**
 * A file being sent (DEV/PLAN-attachment-bubbles-multi-pick.md): the sent file card's layout (a 72dp type tile, the
 * name in two lines at most, the size, "…" until known) with the upload disc over the tile — the ring and the percent
 * in its middle; the disc cancels; failed: it retries and a 44dp ✕ at the tile's corner gives the file up.
 */
std::string PendingFileRml(const PendingUpload& upload);
/**
 * A voice message being sent: the finished voice bubble itself (same card, avatar, play button, waveform, length and
 * clock, in our colour), with the upload disc laid over the play button — the ring and the percent in its middle; the
 * disc cancels; failed: it retries and a 44dp ✕ at the card's corner gives it up. `facts` and `timestamp_ms` give the
 * avatar and the clock the sent bubble will have. The length is the one in the file's name (`upload.title`).
 */
std::string PendingVoiceRml(const PendingUpload& upload, const TranscriptFacts& facts, int64_t timestamp_ms);
/** The bubble of item `upload` by its kind: PendingFileRml for a file, PendingPictureRml for a picture or a video. */
std::string PendingUploadRml(const PendingUpload& upload);
/** The same, a voice message with the avatar and clock the transcript gives our own bubbles. */
std::string PendingUploadRml(const PendingUpload& upload, const TranscriptFacts& facts, int64_t timestamp_ms);
} // namespace pp::dude::present
