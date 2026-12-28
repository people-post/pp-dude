#include "product/MessagingParts.h"

#include "messaging/hub/ConversationsHub.h"
#include "messaging/hub/SessionRuntimes.h"

namespace pp::dude::product {

MessagingParts PartsOf(::pp::messaging::SessionRuntimes& runtimes, ::pp::messaging::ConversationsHub& hub) {
  return MessagingParts{.account = &runtimes.own_account,
                        .people = &runtimes.known_people,
                        .registrations = &runtimes.registrations,
                        .relays = &runtimes.relays,
                        .node_relays = &runtimes.relays.NodeRelays(),
                        .owner_pay = &hub.OwnerPay(),
                        .files = &hub.Files()};
}

} // namespace pp::dude::product
