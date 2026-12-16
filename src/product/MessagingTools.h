#pragma once

#include "ai/ToolRegistry.h"
#include "messaging/hub/ConversationsFacade.h"

#include <functional>
#include "product/types/Names.h"

namespace pp::dude::product {

// Native messaging / people / identity tools as an MCP-shaped provider.
class MessagingToolProvider : public IToolProvider {
public:
  /** `on_registered`: called (on the tool's worker thread) after a registration this provider's tool made succeeded. */
  explicit MessagingToolProvider(ConversationsFacade& messaging, std::function<void()> on_registered = {});

  std::string Id() const override;
  std::vector<ToolDescriptor> ListTools() override;

private:
  ConversationsFacade& messaging_;
  std::function<void()> on_registered_;
};

// Convenience: register MessagingToolProvider into an existing registry.
void RegisterMessagingTools(ToolRegistry& registry, ConversationsFacade& messaging,
                            std::function<void()> on_registered = {});

} // namespace pp::dude::product
