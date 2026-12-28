#pragma once

#include "ai/ToolRegistry.h"
#include "messaging/hub/ConversationsFacade.h"
#include "account/hub/ProviderRegistrations.h"

#include <functional>
#include "product/types/Names.h"

namespace pp::dude::product {

// Native messaging / people / identity tools as an MCP-shaped provider.
class MessagingToolProvider : public IToolProvider {
public:
  /**
   * `registrations`: the account's (the facade's hub's). `on_registered`: called (on the tool's worker thread) after a
   * registration this provider's tool made succeeded.
   */
  MessagingToolProvider(ConversationsFacade& messaging, ProviderRegistrations& registrations,
                        std::function<void()> on_registered = {});

  std::string Id() const override;
  std::vector<ToolDescriptor> ListTools() override;

private:
  ConversationsFacade& messaging_;
  ProviderRegistrations& registrations_;
  std::function<void()> on_registered_;
};

// Convenience: register MessagingToolProvider into an existing registry.
void RegisterMessagingTools(ToolRegistry& registry, ConversationsFacade& messaging,
                            ProviderRegistrations& registrations, std::function<void()> on_registered = {});

} // namespace pp::dude::product
