#pragma once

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

} // namespace pp::dude::present
