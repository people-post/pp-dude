#pragma once

namespace pp::account {
class OwnAccount;
class KnownPeople;
class ProviderRegistrations;
} // namespace pp::account

namespace pp::delivery {
class RelayAccess;
class NodeRelayAccess;
} // namespace pp::delivery

namespace pp::messaging {
class ConversationsHub;
struct SessionRuntimes;
class RelayOwnerPay;
class ChatFiles;
} // namespace pp::messaging

namespace pp::dude::product {

/**
 * The parts of messaging the pages call: the session's four (our own account, the people we know, the registrations,
 * our relays and the node relays among them), paying a node relay's owner, and the chats' files. One bundle, handed to
 * the presenters at the moment the conversations facade is and taken back with it: all set while the facade is bound,
 * all null before and after, so "no facade yet" stays the one gate. Each part lives as long as the profile session
 * (ProductStack::Parts); a closed part answers as messaging that is not up does.
 */
struct MessagingParts {
  ::pp::account::OwnAccount* account = nullptr;
  ::pp::account::KnownPeople* people = nullptr;
  ::pp::account::ProviderRegistrations* registrations = nullptr;
  ::pp::delivery::RelayAccess* relays = nullptr;
  ::pp::delivery::NodeRelayAccess* node_relays = nullptr;
  ::pp::messaging::RelayOwnerPay* owner_pay = nullptr;
  ::pp::messaging::ChatFiles* files = nullptr;
};

/**
 * The parts of a session: the four from its runtimes, the owner's pay and the chats' files from the hub on them. Each
 * lives as long as the runtimes and the hub.
 */
MessagingParts PartsOf(::pp::messaging::SessionRuntimes& runtimes, ::pp::messaging::ConversationsHub& hub);

} // namespace pp::dude::product
