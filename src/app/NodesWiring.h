#pragma once

#include "present/nodes/NodesPorts.h"
#include "product/MessagingParts.h"

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace pp::messaging {
class ConversationsFacade;
}

namespace pp::delivery {
class RelayAccess;
}

namespace pp::dude::present {
class NodesController;
}

namespace pp::dude::view {
struct NodeModels;
}

namespace pbr {

using pp::messaging::ConversationsFacade;

/**
 * The engine says the relay lists changed (RelayAccess::SetOnOurRelaysChanged) to one callback: My relays and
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
 * `who`'s watch over `watchers`: each call sets the relays' one callback again too, as My relays always did.
 */
std::function<void(std::function<void()> changed)> WatchRelayChanges(pp::delivery::RelayAccess& relays,
                                                                     std::shared_ptr<RelayChangeWatchers> watchers,
                                                                     std::string who);

/**
 * The node screens' engine calls (pp-dude projects/node-screens) over the facade and the parts: the node relays and the
 * invites as facts, by the names this device shows, and each change by relay key. `claim`: the owner's claim of a new
 * node (NodeClaimFlow), the link it added.
 */
pp::dude::present::NodesCommands NodesCommandsFor(ConversationsFacade& facade,
                                                  const pp::dude::product::MessagingParts& parts,
                                                  std::shared_ptr<RelayChangeWatchers> watchers,
                                                  std::function<Roe<std::string>(const std::string& text)> claim);

/**
 * The node screens' models (UI's, view/nodes): what the person does on them goes to the controller `nodes` gives at
 * that moment (none, before it is made or after a reset: nothing happens). Made before the settings model binds them.
 */
std::unique_ptr<pp::dude::view::NodeModels> NodeModelsFor(std::function<pp::dude::present::NodesController*()> nodes);

/** Where the node screens' controller shows what it made: `models`, and Me's badge on the Nodes row. */
pp::dude::present::NodesViewPorts NodesViewPortsFor(pp::dude::view::NodeModels& models,
                                                    std::function<void(int count)> badge);

} // namespace pbr
