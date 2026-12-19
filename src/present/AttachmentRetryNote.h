#pragma once

#include "messaging/types/FileAskBlocked.h"  // AskForFile's error codes
#include "messaging/types/TranscriptViews.h" // TranscriptFileAsk

#include <cstdint>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** What the app knows about a download the person retried, from the message and the device (no fetch internals). */
struct RetryFacts {
  /** The card was tapped on Retry in this run. */
  bool retried = false;
  /** The file is in the failed state now (not downloading, not ready). */
  bool failed = false;
  /** The OS reports no usable network. */
  bool device_offline = false;
  /** The message's attachment url is non-empty: a server copy was announced. */
  bool has_server_copy = true;
};

/** The line a failed card shows in place of the generic one after a Retry. */
enum class RetryNote {
  None,
  NoNetwork,
  /** No server copy: the file was sent peer-direct only, so only the sender's device can serve it. */
  SenderDirectOnly,
  /** The retry ended without a reason the app can tell. */
  Failed,
};

/** None unless the card was retried and is failed; then the first reason that holds, in the order of the enum. */
RetryNote DecideRetryNote(const RetryFacts& facts);

/** The locale key of the line, nullptr for None. */
const char* RetryNoteKey(RetryNote note);

/** A fixed word for the log (no file or contact names), "none" for None. */
const char* RetryNoteWord(RetryNote note);

/**
 * What a failed card of a received file says and offers about asking its sender for it (pp-cpp-comms
 * projects/file-delivery § The file ask): the sender's last answer that gave no place, else that we asked, in place of
 * the generic line and of a retry's note; and "Ask for it" whenever an ask may go now.
 */
struct FileAskNote {
  /** Locale key of the line; nullptr: none (the generic line, or a retry's note). */
  const char* note_key = nullptr;
  /** "Ask for it" shows. */
  bool offer_ask = false;
};
FileAskNote DecideFileAskNote(const TranscriptFileAsk& ask);

/**
 * What a refused ask says, from AskForFile's error code (pp-cpp-comms FileAskBlocked): the sender's app can't answer
 * one, asked today already, or (any other code) it couldn't be asked now.
 */
std::string FileAskErrorText(int32_t error_code);

} // namespace pp::dude::present
