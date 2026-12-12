# The app layer's portable logic, run on the Mac and in CI: the system background refresh's runs
# (BackgroundRefreshRun; the platform side is foundation/platform/BackgroundRefresh_*).
pp_browser_add_base_folder_tests(
  pp_core_base
  pp_browser_app_test
  EXTRA_SOURCES ${CMAKE_SOURCE_DIR}/src/app/BackgroundRefreshRun.cpp)
