include(PpBrowserWarnings)

# The view (docs/architecture/SRC_LAYOUT.md, "The view library"): the app's pure UI. It links pp-cpp-ui and
# pp-cpp-common, and the vendored QR encoder (the fence's one library of pure computation); it reads its names through
# view/types/Names.h, not the app's bridge (PP_MODULE: no compat/common/PbrCompat.h).
set(PP_MODULE view)

file(GLOB_RECURSE _pp_view_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
list(FILTER _pp_view_sources EXCLUDE REGEX "/(tests|testing)/")
add_library(pp_dude_view STATIC ${_pp_view_sources})
target_include_directories(pp_dude_view PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(pp_dude_view PUBLIC ui::core pp::common PRIVATE qrcodegen)
pp_browser_apply_warnings(pp_dude_view)

# What the view needs from the system (ViewSystem.h): declared by the view, defined by the target the build names
# here. A test target with PP_VIEW_TEST_SYSTEM set gets the fake (testing/); everything else the app's
# (pp_dude_view_system_app, from i18n and platform).
add_library(pp_dude_view_system INTERFACE)
target_link_libraries(pp_dude_view_system INTERFACE
  "$<IF:$<BOOL:$<TARGET_PROPERTY:PP_VIEW_TEST_SYSTEM>>,pp_dude_view_fake_system,pp_dude_view_system_app>")
target_link_libraries(pp_dude_view INTERFACE pp_dude_view_system)

if(PP_BUILD_TESTS)
  add_library(pp_dude_view_fake_system STATIC testing/FakeViewSystem.cpp testing/FakeViewWindow.cpp)
  target_include_directories(pp_dude_view_fake_system PUBLIC ${CMAKE_SOURCE_DIR}/src)
  target_compile_definitions(pp_dude_view_fake_system PRIVATE PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
  pp_browser_apply_warnings(pp_dude_view_fake_system)
  # Links the whole view into an empty main with the fake ports and only the libraries the view names: a view source
  # that needs the app (a symbol only it defines) fails here, on every platform, even if no test reaches it.
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/view_closure_check_main.cpp "int main() { return 0; }\n")
  add_executable(pp_dude_view_closure_check ${CMAKE_CURRENT_BINARY_DIR}/view_closure_check_main.cpp)
  set_target_properties(pp_dude_view_closure_check PROPERTIES PP_VIEW_TEST_SYSTEM ON)
  target_link_libraries(pp_dude_view_closure_check PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,pp_dude_view>")
  include(pp_lib_rmlui)
  pp_browser_link_rmlui_core(pp_dude_view_closure_check)
  pp_add_test_subdirectory(tests)
endif()
