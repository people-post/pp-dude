#include "ai/tools/ToolRegistryBuild.h"

#include "ai/tools/McpToolProvider.h"
#include "ai/tools/WebSearchProvider.h"

#include <algorithm>
#include "ai/types/Names.h"

namespace pp::dude::ai {

namespace {

// The promoted listing, dropped when the turn that asked for it was stopped while tools/list ran.
class StoppablePromotedProvider : public McpToolProvider {
public:
  StoppablePromotedProvider(McpClient& client, const long list_timeout_s, const std::atomic<bool>* cancel)
      : McpToolProvider("mcp:promoted", client, {.trust_server_annotations = true, .list_timeout_s = list_timeout_s},
                        "feeds"),
        cancel_(cancel) {}

  std::vector<ToolDescriptor> ListTools() override {
    std::vector<ToolDescriptor> tools = McpToolProvider::ListTools();
    if (cancel_ && cancel_->load()) {
      return {};
    }
    return tools;
  }

private:
  const std::atomic<bool>* cancel_;
};

} // namespace

bool RegisterPromotedMcpTools(ToolRegistry& registry, McpClient& promoted_mcp, const long list_timeout_s,
                              const std::atomic<bool>* cancel) {
  StoppablePromotedProvider promoted(promoted_mcp, list_timeout_s, cancel);
  registry.RegisterProvider(promoted);
  return promoted.Listed();
}

bool RegisterMcpServerTools(ToolRegistry& registry, McpClient* promoted_mcp,
                            const std::vector<McpServerRef>& custom_mcps, const long list_timeout_s) {
  bool all_listed = true;
  const auto count_of = [&registry](const std::string& provider) {
    return std::count_if(registry.Tools().begin(), registry.Tools().end(),
                         [&provider](const ToolDescriptor& tool) { return tool.meta.provider == provider; });
  };
  if (promoted_mcp && promoted_mcp->IsRunning()) {
    RegisterPromotedMcpTools(registry, *promoted_mcp, list_timeout_s);
    all_listed = all_listed && count_of("mcp:promoted") > 0;
  }

  for (size_t i = 0; i < custom_mcps.size(); ++i) {
    McpClient* client = custom_mcps[i].client;
    if (!client || !client->IsRunning()) {
      continue;
    }
    // The server's own id names its provider and prefixes its tools: per-provider and per-tool permissions are kept
    // under these names, so they must never come from another server.
    const std::string& server_id = custom_mcps[i].id;
    const std::string prefix = server_id.empty() ? "" : server_id + "__";
    const std::string id = server_id.empty() ? ("mcp:custom_" + std::to_string(i)) : ("mcp:" + server_id);
    McpToolProvider custom(id, *client, {.tool_prefix = prefix, .list_timeout_s = list_timeout_s}, "feeds");
    registry.RegisterProvider(custom);
    all_listed = all_listed && count_of(id) > 0;
  }
  return all_listed;
}

void BuildToolRegistryFromConfig(ToolRegistry& registry, const AppConfig& config, McpClient* promoted_mcp,
                                 const std::vector<McpServerRef>& custom_mcps) {
  registry.Clear();

  WebSearchProvider web_search(config.search);
  registry.RegisterProvider(web_search);

  RegisterMcpServerTools(registry, promoted_mcp, custom_mcps);
}

} // namespace pp::dude::ai
