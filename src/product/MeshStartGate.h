#pragma once

#include <mutex>
#include "product/types/Names.h"

namespace pp::dude::product {

/**
 * Holds the whole mesh back while this profile's identity is not registered (DEV/DESIGN-register-later.md): an
 * install that only uses the AI must not dial the bootstrap nodes, listen on UDP, fetch the mesh directory or join
 * the DHT. The app opens it when the identity is registered (at messaging-ready for an account that has one, when a
 * new account registers, when an account is restored or linked); a bring-up asked for while it was closed then runs
 * once, in the same process.
 *
 * Open from the start (`allowed` true): a request runs at once, as before. Closed: the request is kept, and
 * `SetAllowed(true)` hands it back once. Any thread.
 */
class MeshStartGate {
public:
  /** Opens (true) or closes it. True: a bring-up was held and must run now (it is handed back once). */
  bool SetAllowed(const bool allowed) {
    std::lock_guard<std::mutex> lock(mu_);
    allowed_ = allowed;
    if (allowed && held_) {
      held_ = false;
      return true;
    }
    return false;
  }

  /** A bring-up is asked for. True: run it now; false: it is held until the gate opens. */
  bool RequestBringUp() {
    std::lock_guard<std::mutex> lock(mu_);
    if (allowed_) {
      return true;
    }
    held_ = true;
    return false;
  }

  /** Messaging went away: a held bring-up is forgotten (the next messaging-ready asks again). */
  void Forget() {
    std::lock_guard<std::mutex> lock(mu_);
    held_ = false;
  }

  bool Allowed() const {
    std::lock_guard<std::mutex> lock(mu_);
    return allowed_;
  }

  bool Held() const {
    std::lock_guard<std::mutex> lock(mu_);
    return held_;
  }

private:
  mutable std::mutex mu_;
  bool allowed_ = true;
  bool held_ = false;
};

} // namespace pp::dude::product
