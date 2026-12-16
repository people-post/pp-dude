#include "present/DefaultPinMarker.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

void DefaultPinMarker::BeforeCreate() {
  if (!ports_.has_vault || !ports_.write_flag || ports_.has_vault()) {
    return; // a vault is there already: its flag says what its PIN is; nothing is guessed
  }
  if (ports_.read_flag && ports_.read_flag()) {
    return; // already true (an earlier try): not ours to undo
  }
  early_ = ports_.write_flag(true);
}

void DefaultPinMarker::OnFailed() {
  if (!early_) {
    return;
  }
  if (ports_.has_vault && !ports_.has_vault() && ports_.write_flag) {
    ports_.write_flag(false);
    early_ = false;
  }
  // A vault that exists keeps the flag (and the mark, for TakeEarlyWrite on the retry's success).
}

bool DefaultPinMarker::TakeEarlyWrite() {
  return std::exchange(early_, false);
}

} // namespace pp::dude::present
