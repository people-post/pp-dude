# The app layer's portable policies: background refresh and local developer-log history.
pp_browser_add_base_folder_tests(
  pp_core_base
  pp_browser_app_test
  LINK_LIBS pp_core_diagnostics
  EXTRA_SOURCES ${CMAKE_SOURCE_DIR}/src/app/BackgroundRefreshRun.cpp
    ${CMAKE_SOURCE_DIR}/src/app/DebugLogHistory.cpp)
