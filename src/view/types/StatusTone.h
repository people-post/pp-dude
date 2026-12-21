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

} // namespace pp::dude::view
