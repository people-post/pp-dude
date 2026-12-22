#include "ai/mcp/McpClient.h"
#include "ai/mcp/McpRuntime.h"
#include "ai/tools/ToolRegistryBuild.h"

#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include "ai/types/Names.h"

namespace {

using pp::dude::ai::AppConfig;
using pp::dude::ai::HttpResponse;
using pp::dude::ai::McpConfig;
using pp::dude::ai::Roe;

class McpHttpPostReset {
public:
  ~McpHttpPostReset() { pp::dude::ai::McpClient::SetHttpPost({}); }
};

McpConfig HttpServer(const std::string& id, const std::string& host, const bool enabled = true) {
  McpConfig config;
  config.id = id;
  config.url = "https://" + host + "/mcp";
  config.enabled = enabled;
  return config;
}

} // namespace

// A custom server's tools carry its own id ("<id>__" names, provider "mcp:<id>"), where per-tool and per-provider
// permissions are kept. A disabled server, or one that does not start, before it must not move another's id onto it.
TEST(McpServerIdsTest, EachServerKeepsItsOwnIdWhenAnEarlierOneIsOffOrFailsToStart) {
  McpHttpPostReset reset;
  pp::dude::ai::McpClient::SetHttpPost([](const std::string& url, const std::string& body,
                                          const std::map<std::string, std::string>&, long) -> Roe<HttpResponse> {
    if (body.find("\"tools/list\"") != std::string::npos) {
      const std::string tool = url.find("weather.test") != std::string::npos ? "forecast" : "other";
      return HttpResponse{.status_code = 200,
                          .body = R"({"jsonrpc":"2.0","id":1,"result":{"tools":[{"name":")" + tool +
                                  R"(","description":"d","inputSchema":{"type":"object"}}]}})"};
    }
    return HttpResponse{.status_code = 200, .body = R"({"jsonrpc":"2.0","id":1,"result":{}})"};
  });

  AppConfig config;
  config.mcp_servers.push_back(HttpServer("off", "off.test", false));
  McpConfig gone;
  gone.id = "gone";
  gone.command = "/nonexistent/pp-mcp-server-that-does-not-exist";
  config.mcp_servers.push_back(gone);
  config.mcp_servers.push_back(HttpServer("weather", "weather.test"));

  pp::dude::ai::McpRuntime runtime;
  EXPECT_FALSE(runtime.Start(config, AppConfig{})); // "gone" did not start
  const std::vector<pp::dude::ai::McpServerRef> custom = runtime.Custom();
  ASSERT_EQ(custom.size(), 1u);
  EXPECT_EQ(custom[0].id, "weather");

  pp::dude::ai::ToolRegistry registry;
  EXPECT_TRUE(pp::dude::ai::RegisterMcpServerTools(registry, nullptr, custom));
  std::set<std::string> names;
  for (const pp::dude::ai::ToolDescriptor& tool : registry.Tools()) {
    names.insert(tool.definition.name + " " + tool.meta.provider);
  }
  EXPECT_EQ(names, (std::set<std::string>{"weather__forecast mcp:weather"}));
  runtime.Stop();
}
