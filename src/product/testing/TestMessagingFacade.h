#pragma once

#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ConversationsHub.h"

#include "core/base/testing/TeardownLikeTheApp.h"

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

private:
  pp::core::test::TestOwner<ConversationsHub> hub_;
  ConversationsFacade facade_;
};

} // namespace pp::dude::product
