#pragma once

#include "view/ChatWidgetTypes.h"
#include "view/types/StatusTone.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace pp::dude::view {

// The transcript's markup (docs/architecture/SRC_LAYOUT.md: the look is the view's). present maps each message to the
// plain rows below (what a bubble, card or line says); these functions turn them into the RML the chat binds.

// ---- Small parts.

/**
 * A click handler's string argument: backslash-escaped for the invoker's single-quoted literal, then HTML-attribute-
 * escaped — it sits in a double-quoted RML attribute (data-event-click="fn('...')") the DOM parser decodes before the
 * invoker sees it, so a raw '"' would end the attribute whatever the JS-side escaping. Ids and emoji can come from a peer.
 */
std::string JsArgInAttribute(const std::string& value);

/**
 * A centred grey line (system rows, group events, failures). `lines_below` break under it in the same pill; a line break
 * inside any of them does not (RML folds it into a space).
 */
std::string SystemLineRml(const std::string& text, const std::vector<std::string>& lines_below = {});

/** The music card's cover without a picture (also what a cover becomes under the PIN lock: DropPictureImages). */
inline constexpr const char* kAudioCoverNoteRml =
    "<svg class=\"chat-audio-cover-note\" src=\"../icons/v2/music.svg\" width=\"24\" height=\"24\"></svg>";

/** How a message travelled, drawn before its time: device to device, through a server, or not drawn (local, unknown). */
enum class TranscriptRoute { None, Direct, Relay };

/** A message's time as a bubble or card shows it, and what goes before it. */
struct TranscriptTime {
  /** The clock time (MessageClockLabel); empty when unknown. */
  std::string clock;
  TranscriptRoute route = TranscriptRoute::None;
  /** Our message carries a send mark (queued, failed): it has not travelled, so no route shows. */
  bool send_marked = false;
  /** The node relay that carried it ("Via your node"); empty for none. */
  std::string via_node;
};

/**
 * How a message travelled, before its time: a small icon — two dots joined by a line (device to device), or the line
 * broken by a closed padlock (through a server) — then, when a node relay carried it, whose ("Via your node · "), in
 * the time's own size and colour. Nothing for no route, and nothing while our own message is still queued or failed.
 */
std::string RouteRml(const TranscriptTime& time);
/**
 * The time of an attachment bubble, by the rule of a text bubble's: its route icon and the clock time, whenever the
 * time is known, in a div of `css_class`. Phones only (the stylesheet hides it on the desktop, which has the meta line).
 */
std::string AttachmentClockRml(const TranscriptTime& time, const char* css_class);

/** An answer's chat actions as inline suggestion buttons (send_chat_action('__ENTRY__', N), N its index). */
std::string ChatActionButtonsRml(const std::vector<std::string>& labels);
/**
 * An assistant's markup with its chat actions' buttons added (inside its closing stack, when it is one), unless it has
 * buttons of its own or a working-set chip (the panel owns those rows' actions: never dumped into the bubble).
 */
std::string AddChatActionButtons(const std::string& assistant_rml, const std::vector<std::string>& labels);

// ---- Pictures.

/** The size a picture shows at in its chat bubble, in dp. */
struct PictureBubbleSize {
  int width_dp = 0;
  int height_dp = 0;
  int image_height_dp = 0; ///< the drawn picture's height (== height_dp unless cropped)
  int image_offset_dp = 0; ///< how far above the clip's top the picture starts (0 unless cropped)
};

/** The phone's picture bubble box: about three quarters of a 390dp phone's transcript (Kenneth 2026-11-09: like
 *  WhatsApp, "two thirds to three quarters"), and no taller than about 1.25 of that. */
inline constexpr int kPictureBubbleMaxWidthDp = 292;
inline constexpr int kPictureBubbleMaxHeightDp = 360;
/** A small picture is enlarged just enough for its short side to reach this, never past the box. */
inline constexpr int kPictureBubbleMinShortSideDp = 120;

/**
 * A `width_px` x `height_px` picture laid out for the bubble: scaled to the box width (never enlarged past what its
 * short side needs to reach kPictureBubbleMinShortSideDp; at least 1dp a side). A picture taller than the box keeps
 * the full width and is cropped to the box height, its middle showing (`image_height_dp` > `height_dp`, the picture
 * drawn `image_offset_dp` above the clip). {0, 0} when the size is unknown.
 */
PictureBubbleSize FitPictureInBubble(int width_px, int height_px);

/** The click attribute of a picture that opens big: ` data-event-click="open_picture('<id>')"` (a chat's and an AI question's). */
std::string PictureTapAttr(const std::string& message_id);

/** What a chat picture's clip shows: its preview file, or a placeholder of the picture's size until there is one. */
struct ChatPictureSource {
  bool placeholder = false;
  std::string local_path;
  int width_px = 0;
  int height_px = 0;
};
/**
 * A chat picture's clip box (B203), laid out for the picture's size: its preview at `local_path`, or, with
 * `placeholder` (or no path), an empty box of the same size (class chat-picture-placeholder). A tap on either opens the
 * full picture (open_picture with the message id only). The clip carries `pic-id` (the message) and `pic-hash` (its
 * bytes, hex) for ReplacePictureClip.
 */
std::string ChatPictureClipRml(const std::string& message_id, const std::string& hash_hex,
                               const ChatPictureSource& picture);
/** Puts `clip_rml` in place of the picture clip of `message_id` in a row's RML; false when the row has none. */
bool ReplacePictureClip(std::string& rml, const std::string& message_id, const std::string& clip_rml);
/** The row shows the placeholder of the picture with these bytes (hex). */
bool RowShowsPicturePlaceholder(const MessageDisplayRow& row, const std::string& hash_hex);
/**
 * Every chat picture in a row's RML becomes its placeholder (its <img> taken out), a video's poster leaves its frame
 * empty and a sound file's cover becomes the music note: the lock wipes the files they show, and a drawing must not
 * ask for them again. True when something changed.
 */
bool DropPictureImages(std::string& rml);

// ---- Downloads and uploads.

/** Where a card that is not downloaded stands: its ring, its Download button, or its failed line with Retry (and "Ask
 *  for it" where the file ask offers it). */
enum class AttachmentFetch { Downloading, Pending, Failed };
/**
 * The state part of a card that is not downloaded as the element a tap on it redraws on its own: `dl-card` is the
 * attachment key (so every card of the same file is found), `dl-msg` the message the buttons name, `dl-disc` where a
 * file's percent sits. The inner markup alone is what a download's progress puts in the element (no row is rebuilt).
 */
std::string DownloadStateCardRml(const std::string& message_id, AttachmentFetch fetch, const std::string& key,
                                 int percent, bool percent_in_disc, const std::string& failed_note_key = {},
                                 bool offer_ask = false);
/** `failed_note_key`: a failed card's line in place of the generic one; `offer_ask`: "Ask for it" beside Retry. */
std::string DownloadStateCardInnerRml(const std::string& message_id, AttachmentFetch fetch, const std::string& key,
                                      int percent, bool percent_in_disc, const std::string& failed_note_key = {},
                                      bool offer_ask = false);

/**
 * The one switch between the two ways of showing progress: true, the ring filled clockwise from 12 o'clock by the
 * percent (a conic-gradient decorator); false, the fallback — the ring spins (no amount) and the percent says it.
 */
inline constexpr bool kPendingProgressRing = true;
/** The ring's `decorator` value at `percent`: none at 0 (no sliver at the seam), a whole circle at 100. */
std::string PendingRingDecorator(int percent);
/** The line under the disc: "67%". */
std::string PendingPercentText(int percent);
/**
 * The ring's, the percent's and the thumbnail's elements of item `row_id` ("<row id>-ring" …): the progress refresh
 * writes into the first two only, the lock takes the third out. Each bubble has its own.
 */
std::string PendingRingElementId(const std::string& row_id);
std::string PendingPercentElementId(const std::string& row_id);
std::string PendingThumbElementId(const std::string& row_id);
/**
 * Takes the picture out of upload item `row_id`'s bubble markup (its thumbnail file is gone): the clip shows the grey
 * placeholder, as a bubble drawn without a thumbnail does. False when `rml` has no such picture.
 */
bool DropPendingThumbImage(std::string& rml, const std::string& row_id);

/** An attachment being sent, as its bubble shows it. */
struct PendingUploadCard {
  enum class State { Uploading, Cancelling, Failed };
  enum class Kind { Picture, Video, File, Voice };
  State state = State::Uploading;
  Kind kind = Kind::Picture;
  std::string row_id;
  std::string title;
  std::string size_text;
  std::string thumb_path;
  int width_px = 0;
  int height_px = 0;
  bool size_known = false;
  int percent = 0;
};
/**
 * The picture being sent, drawn as our picture bubble while it uploads: the same card and clip box as the sent picture,
 * its thumbnail or a grey placeholder of that size, and a 48dp dark disc in the middle — uploading: the ring fills with
 * the percent, a ✕ cancels (cancel_attachment_send), the percent under it; cancelling: it only spins; failed: it
 * retries (retry_attachment_send) and a ✕ in the top-right corner (a 44dp target) gives the picture up
 * (discard_attachment_send). A video draws the sent video's card and frame instead: its poster, or the bare frame.
 */
std::string PendingPictureCardRml(const PendingUploadCard& upload);
/** A file being sent: the sent file card's layout with the upload disc over the type tile (the percent in its middle). */
std::string PendingFileCardRml(const PendingUploadCard& upload);
/** A voice message being sent: the upload disc laid over the voice bubble's play button (and the ✕ when it failed). */
std::string PendingVoiceOverlayRml(const PendingUploadCard& upload);

/** A pp card file's name (`.ppcard`, any case, after at least one character): a contact's or a key's card file. */
bool IsCardFileName(const std::string& name);
/** The type tile's text for a file name: its extension in capitals, at most 4 letters or digits; else empty (icon). */
std::string FileTypeTileLabel(const std::string& name);
/**
 * The colour family of a type tile label (FileTypeTileLabel's result, in capitals): "txt", "pdf", "zip", "doc", "xls",
 * or "other" (no label, or one with no family). The send preview paints its type badges by it (class `ps-kind--<kind>`).
 */
std::string FileTypeTileKind(const std::string& label);

// ---- The transcript's rows.

/** Markup made elsewhere, shown as it is: an AI answer's own body, a voice bubble, a music card. */
struct TranscriptPrebuilt {
  std::string rml;
};
struct TranscriptSystemLine {
  std::string text;
  /** Lines of the app's own under `text`, in the same pill (a group's lost-changes line). */
  std::vector<std::string> lines_below;
};
/** A call record: state icon + duration or short outcome word + the time, in a small pill on the starter's side. */
struct TranscriptCallRow {
  bool connected = false;
  /** A tap calls back (a 1:1 call), with the record's type. */
  bool tappable = false;
  bool video = false;
  /** The state icon (a file stem under icons/v2) and the words. */
  std::string icon;
  std::string text;
  /** How the record travelled, shown only for a call that connected. */
  TranscriptRoute route = TranscriptRoute::None;
  std::string clock;
};
/** What an action card is about: its glyph. */
enum class CardGlyph { Group, Node, Pay };
/**
 * A message that asks the person to act (node-screens ND004, DESIGN § 5.4): a group's invitation or its owner
 * unreachable, a node invite, a node payment. Its heading, words, a status line and buttons; one card for every kind.
 * Answered, it gives way to a line (no card, no buttons).
 */
struct TranscriptActionCard {
  std::string message_id;
  CardGlyph glyph = CardGlyph::Group;
  /** Ours (we sent it): drawn on our side. */
  bool ours = false;
  std::string title;
  std::string body;
  /** A line under the words: how many are in a group and what joining shares; none: no such line. */
  std::optional<std::string> status_line;
  /** The status line's colour. */
  StatusTone tone = StatusTone::Ok;
  std::vector<std::string> action_labels;
};
struct TranscriptDeleted {
  bool ours = false;
};
struct TranscriptUnsupported {};
/** A contact card: the person's round avatar (photo, else letter on a colour), the name, "Contact card", the time. */
struct TranscriptContactCard {
  std::string message_id;
  std::string name;
  std::string photo;
  std::string letter;
  int tone = 0;
  /** A card that can be read opens the person's page. */
  bool tappable = false;
  TranscriptTime time;
};
/**
 * A card file (`.ppcard`) that was read, in the file card's frame: for an account, the contact card's look; for keys
 * only, the card tile, the holder, "Key card" and the first key's fingerprint and role. A tap opens it
 * (open_card_file); one that cannot be read stays a TranscriptFileCard.
 */
struct TranscriptCardFile {
  enum class Kind { Account, KeysOnly };
  std::string message_id;
  Kind kind = Kind::KeysOnly;
  /** The card's name as written (the holder's word, data); the presenter passes "Card file" for an empty one. */
  std::string title;
  /** Account: the avatar, as TranscriptContactCard's. */
  std::string photo;
  std::string letter;
  int tone = 0;
  /** Keys only: the first key's fingerprint (display form), its role in words, and how many keys follow it. */
  std::string fingerprint;
  std::string role;
  int more_keys = 0;
  TranscriptTime time;
};
/** A transaction: its summary, then the asset, amount and direction, and its status when known. */
struct TranscriptTxCard {
  std::string summary;
  bool has_fields = false;
  std::string asset;
  std::string amount;
  std::string direction;
  /** The status line in words; empty for none. */
  std::string status_line;
};
/** A picture in its frame, the time in a row under it. */
struct TranscriptPictureCard {
  std::string message_id;
  std::string hash_hex;
  ChatPictureSource picture;
  TranscriptTime time;
};
/** A video: its poster in a frame (or the bare frame naming the file), the play disc, the size and the time under it. */
struct TranscriptVideoCard {
  std::string message_id;
  std::string poster_path;
  int width_px = 0;
  int height_px = 0;
  std::string label;
  std::string size_text;
  TranscriptTime time;
};
/** A file on disk (or to be opened on demand): its type tile, name, size and time; a tap opens it. */
struct TranscriptFileCard {
  std::string message_id;
  std::string label;
  std::string size_text;
  TranscriptTime time;
};
/** An attachment not here yet: its name, size, then the ring, the Download button or the failed line, and the time. */
struct TranscriptWaitingCard {
  std::string message_id;
  std::string label;
  std::string size_text;
  /** Too large to receive: a line says so in place of the download state. */
  bool too_large = false;
  AttachmentFetch fetch = AttachmentFetch::Pending;
  std::string download_key;
  int download_percent = -1;
  bool percent_in_disc = true;
  /** Failed: the line's locale key in place of the generic one (the file ask's); empty: the generic line. */
  std::string failed_note_key;
  /** Failed: "Ask for it" (ask_for_file) beside Retry. */
  bool offer_ask = false;
  TranscriptTime time;
};
/** One tappable or highlighted piece of a message's text. */
struct TranscriptTextMark {
  enum class Kind { Link, Mention, Everyone };
  Kind kind = Kind::Link;
  size_t begin = 0;
  size_t end = 0;
  /** Its index among the message's links, or among its mentions (what the click names). */
  size_t index = 0;
  /** What it shows: a link's display form; a mention, exactly the bytes it covers. */
  std::string shown;
};
/** A text bubble. */
struct TranscriptTextBubble {
  std::string message_id;
  bool ours = false;
  /** An AI answer shared with the chat: the "shared" badge above it. */
  bool shared_badge = false;
  /** The message id kept to id characters, for the clicks; empty: no tappable parts. */
  std::string id_arg;
  /** A reply's quote, shown as a block on top; none: no quote. */
  std::optional<std::string> quote;
  /** The words (a reply's own, under its quote), and their links and mentions (byte ranges in `text`). */
  std::string text;
  std::vector<TranscriptTextMark> marks;
  /** The time line inside the bubble ("Edited 18:32"); empty: none. */
  std::string clock;
  TranscriptTime time;
  std::vector<std::string> action_labels;
  /**
   * A long text folds (TextFoldCut): its start, "…" and "Show more", which calls toggle_fold('<id_arg>'). Set where that
   * action is bound and the list is one people write to; an AI thread's own answers stay whole. No id_arg: drawn whole.
   */
  bool folds = false;
  /** A folded text shown whole, "Show less" under it. */
  bool expanded = false;
};

using TranscriptBody = std::variant<TranscriptPrebuilt, TranscriptSystemLine, TranscriptCallRow, TranscriptActionCard,
                                    TranscriptDeleted, TranscriptUnsupported, TranscriptContactCard, TranscriptTxCard,
                                    TranscriptPictureCard, TranscriptVideoCard, TranscriptFileCard, TranscriptCardFile,
                                    TranscriptWaitingCard, TranscriptTextBubble>;

/** A row's bubble, card or line. */
std::string TranscriptBodyRml(const TranscriptBody& body);
/** The body shows a deleted message's note (a row with no message menu). */
bool TranscriptBodyIsDeleted(const std::string& content_rml);

/** One emoji's chip under a message. */
struct TranscriptReactionChip {
  std::string emoji;
  size_t count = 0;
  bool mine = false;
};
/** What hangs on a row's body: the AI question it answers, the reaction chips, the other annotations' badges. */
struct TranscriptRowDress {
  std::string message_id;
  std::optional<std::string> asked_question;
  std::vector<TranscriptReactionChip> reactions;
  std::vector<std::string> badges;
};
/**
 * How many lines reaction chips hung on a bubble or card take: each line is filled by width, six chips without counts
 * and fewer with them, so a line fits a phone's width; as many lines as that needs. 0 for none. The row keeps room
 * below for them (MessageDisplayRow::reaction_lines).
 */
size_t ReactionLineCount(const std::vector<TranscriptReactionChip>& chips);
/**
 * Puts the asked question on top of `content`, the reaction chips in or after its bubble, the badges after it. Returns
 * the lines of chips hung on a bubble or card (ReactionLineCount); 0 when there are none or they follow in the flow,
 * where they wrap in the row and need no room below.
 */
size_t DressTranscriptRow(std::string& content, const TranscriptRowDress& dress);
/** An annotation whose message is not in the transcript, on its own line. */
std::string OrphanAnnotationRml(const std::string& text);
/**
 * A group sender's name at the top of their first bubble of a run, in their colour (`tone`); a tap opens their page.
 * False when `content` has no received bubble (cards and calls keep the name as a line above).
 */
bool AddGroupSenderName(std::string& content, const std::string& message_id, const std::string& name, int tone);
/** "Only you" on the line above an AI answer only this device has (the "Shared" badge's place and look). */
void AddOnlyYouMark(std::string& content);
/** Our message's send mark, just left of its bubble or card. */
enum class TranscriptSendMark { None, Queued, Failed };
void AddSendMark(std::string& content, TranscriptSendMark mark, const std::string& message_id);
/**
 * The last bubble of a run gets a speech-bubble tail: a small element at the bubble's bottom corner (received: left,
 * sent: right) plus classes that square that corner. Bubbles without a background (deleted) get none.
 */
bool AddBubbleTail(std::string& content, bool ours);

} // namespace pp::dude::view
