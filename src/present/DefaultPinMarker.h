#pragma once

#include <functional>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Keeps `pin_is_default` true from the moment a vault is about to be made with the app's default PIN (the silent first
 * start, "Just continue"), not only after the whole unlock-and-ready has succeeded: a kill or a messaging failure in
 * between would otherwise leave a default-PIN vault the next launch asks a PIN page for (DEV/DESIGN-register-later.md).
 *
 * - BeforeCreate: no vault yet → the flag is written true now (remembered as ours).
 * - OnFailed: the completion failed → our early write is undone when still no vault exists (a vault that was made keeps
 *   the flag: it is the default PIN's).
 * - TakeEarlyWrite: the gate's own `set_pin_is_default(true)` after success: true once when the flag was already
 *   written here, so the app still announces the PIN mode change it would have seen as a change.
 *
 * App-side only; the unlock gate is not changed.
 */
class DefaultPinMarker {
public:
  struct Ports {
    /** The vault file exists. */
    std::function<bool()> has_vault;
    /** Reads / writes the saved preference; `write` returns whether it was saved. */
    std::function<bool()> read_flag;
    std::function<bool(bool is_default)> write_flag;
  };

  void BindPorts(Ports ports) { ports_ = std::move(ports); }

  void BeforeCreate();
  void OnFailed();
  bool TakeEarlyWrite();

private:
  Ports ports_;
  bool early_ = false;
};

} // namespace pp::dude::present
