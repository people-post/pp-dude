# The assistant's built-in tool providers (web search, MCP servers) and the registry built from them.
pp_browser_add_lib_library(pp_dude_ai_tools
  SOURCES
    McpToolAdapter.cpp
    McpToolProvider.cpp
    ToolRegistryBuild.cpp
    WebSearchProvider.cpp
    WebSearchTool.cpp
  PUBLIC_LIBS
    pp_dude_ai
    pp_dude_ai_mcp
    pp_dude_config
    CURL::libcurl)

pp_add_test_subdirectory(tests)
