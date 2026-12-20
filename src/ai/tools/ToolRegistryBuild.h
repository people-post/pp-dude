#pragma once

#include "ai/ToolRegistry.h"
#include "ai/mcp/McpClient.h"
#include "ai/mcp/McpRuntime.h"
#include "config/Config.h"

#include <atomic>
#include <string>
#include <vector>
#include "ai/types/Names.h"

namespace pp::dude::ai {

// Clears and fills registry with web_search + MCP tools from AppConfig.
void BuildToolRegistryFromConfig(ToolRegistry& registry, const AppConfig& config, McpClient* promoted_mcp,
                                 const std::vector<McpServerRef>& custom_mcps = {});

// Adds the tools of the running MCP servers: the promoted one, then the custom ones, each as provider "mcp:<id>" with
// "<id>__" before its tool names (an empty id: "mcp:custom_<i>", no prefix). A name already in the registry is
// skipped. `list_timeout_s` bounds each tools/list (0 = the transport's default). True when every server given listed
// at least one tool.
bool RegisterMcpServerTools(ToolRegistry& registry, McpClient* promoted_mcp,
                            const std::vector<McpServerRef>& custom_mcps, long list_timeout_s = 0);

// Adds the promoted MCP server's tools (the feeds); a name already in the registry is skipped.
// `list_timeout_s` bounds the tools/list request (0 = the transport's default). True when tools/list answered.
// `cancel`: when set by the time tools/list returns, nothing is registered.
bool RegisterPromotedMcpTools(ToolRegistry& registry, McpClient& promoted_mcp, long list_timeout_s = 0,
                              const std::atomic<bool>* cancel = nullptr);

} // namespace pp::dude::ai
