#pragma once

#include "present/nodes/NodesPorts.h"

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace pp::messaging {
class ConversationsFacade;
}

namespace pbr {

using pp::messaging::ConversationsFacade;

/**
 * The engine says the relay lists changed (ConversationsFacade::SetOnOurRelaysChanged) to one callback: My relays and
 * the node screens each set theirs here, by name, and the one callback calls every one. Any thread.
 */
class RelayChangeWatchers {
public:
  /** `who`'s callback, in place of the one it set before; null: none. */
  void Set(const std::string& who, std::function<void()> changed);
  void Fire();

private:
  std::mutex mutex_;
  std::map<std::string, std::function<void()>> watchers_;
};

/**
 * `who`'s watch over `watchers`: each call sets the facade's one callback again too, as My relays always did (the hub
 * under the facade may be new after a profile reset).
 */
std::function<void(std::function<void()> changed)> WatchRelayChanges(ConversationsFacade& facade,
                                                                     std::shared_ptr<RelayChangeWatchers> watchers,
                                                                     std::string who);

/**
 * The node screens' engine calls (pp-dude projects/node-screens) over the messaging facade: the node relays and the
 * invites as facts, by the names this device shows, and each change by relay key. `claim`: the owner's claim of a new
 * node (NodeClaimFlow), the link it added.
 */
pp::dude::present::NodesCommands NodesCommandsFor(ConversationsFacade& facade,
                                                  std::shared_ptr<RelayChangeWatchers> watchers,
                                                  std::function<Roe<std::string>(const std::string& text)> claim);

} // namespace pbr
