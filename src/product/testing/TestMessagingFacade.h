#pragma once

#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ConversationsHub.h"
#include "messaging/hub/SessionRuntimes.h"

#include "core/base/testing/TeardownLikeTheApp.h"

#include "product/MessagingParts.h"
#include "product/types/Names.h"

namespace pp::dude::product {

/**
 * A conversations facade over a hub that opens no profile, owned as the app's session owns one (torn down on its
 * owner's thread): what a test needs to register the messaging tools or read the facade's answers without a profile.
 * The session is what may hold a hub (capability-repos CR030, messaging's interface.txt); a screen's test takes the
 * facade from here.
 */
class TestMessagingFacade {
public:
  TestMessagingFacade() : facade_(*hub_) {}
  ConversationsFacade& Facade() { return facade_; }
  /** The hub's parts, as the app hands them out with the facade. */
  MessagingParts Parts() { return PartsOf(runtimes_, *hub_); }

private:
  SessionRuntimes
      runtimes_; // the session's, as the app's: the hub borrows them, so they outlive it (never opened here)
  pp::core::test::TestOwner<ConversationsHub> hub_{runtimes_};
  ConversationsFacade facade_;
};

} // namespace pp::dude::product
