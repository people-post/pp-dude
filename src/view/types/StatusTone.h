#pragma once

namespace pp::dude::view {

/**
 * The colour a state is drawn in: a row's dot, a chip, a card's status line (node-screens ND008). One RCSS family,
 * `tone-ok|pending|attention|problem|quiet`, draws it everywhere.
 */
enum class StatusTone {
  /** Green: working, paid, joined. */
  Ok,
  /** Muted (accent): on its way, waiting for the other side. */
  Pending,
  /** Orange: the person is asked to act (a payment due, an invite to answer). */
  Attention,
  /** Red: not working, refused. */
  Problem,
  /** Grey: off, left, ended. */
  Quiet,
};

/** `ok`, `pending`, `attention`, `problem`, `quiet`: the `tone-*` RCSS family's suffix. */
inline const char* StatusToneWord(const StatusTone tone) {
  switch (tone) {
    case StatusTone::Ok:
      return "ok";
    case StatusTone::Pending:
      return "pending";
    case StatusTone::Attention:
      return "attention";
    case StatusTone::Problem:
      return "problem";
    case StatusTone::Quiet:
      return "quiet";
  }
  return "quiet";
}

} // namespace pp::dude::view
