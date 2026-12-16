pp_browser_add_lib_library(pp_dude_ai_mcp
  SOURCES
    McpClient.cpp
    McpRuntime.cpp
    SchemaAdapter.cpp
  PUBLIC_LIBS
    pp_dude_ai
    pp_dude_config
    pp_dude_platform
    CURL::libcurl)

pp_add_test_subdirectory(tests)
