#pragma once

#include "ai/mcp/McpClient.h"
#include "config/Config.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "ai/types/Names.h"

namespace pp::dude::ai {

/** A configured MCP server that started: its config id (McpConfig::id) and its client. */
struct McpServerRef {
  std::string id;
  McpClient* client = nullptr;
};

struct McpRuntime {
  /** A started custom server, with the id it was configured under. */
  struct CustomServer {
    std::string id;
    std::unique_ptr<McpClient> client;
  };

  std::unique_ptr<McpClient> promoted;
  std::vector<CustomServer> custom;

  void Stop();
  /**
   * Starts every enabled server (`request_timeout_s`: an HTTP server's initialize bound, 0 = the transport's
   * default). False when a configured server did not start.
   */
  bool Start(const AppConfig& config, const AppConfig& defaults, long request_timeout_s = 0);
  McpClient* PromotedPtr();
  /**
   * The custom servers running now, each with its own config id. A disabled server, or one that did not start, is not
   * in the list, so the ids come with the clients and never from the config's order.
   */
  std::vector<McpServerRef> Custom() const;

private:
  mutable std::mutex mu_;
};

/** `request_timeout_s`: an HTTP server's initialize bound (0 = the transport's default). */
bool StartMcpClient(McpClient& client, const McpConfig& config, long request_timeout_s = 0);

} // namespace pp::dude::ai
