include(PpBrowserTesting)

# The view's tests: the view alone, with the fake system ports (PP_VIEW_TEST_SYSTEM) reading the assets folder. A
# test that needs the app (its catalogs' words, its libraries) belongs in the top-level tests/.
file(GLOB _pp_view_test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
add_executable(pp_dude_view_test ${_pp_view_test_sources})
set_target_properties(pp_dude_view_test PROPERTIES PP_VIEW_TEST_SYSTEM ON)
target_link_libraries(pp_dude_view_test PRIVATE GTest::gtest GTest::gtest_main pp_dude_view qrcodegen)
target_compile_definitions(pp_dude_view_test PRIVATE PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
include(pp_lib_rmlui)
pp_browser_link_rmlui_core(pp_dude_view_test)
set(PP_MODULE view)
pp_browser_apply_warnings(pp_dude_view_test)
pp_browser_add_gtest(pp_dude_view_test)

# The view's fence: what src/view/ may include (docs/architecture/SRC_LAYOUT.md).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME view_includes COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check/check_view_includes.py)
  # The two theme files the view reads are what scripts/ui/gen_theme_colors.py makes of the tokens and the template.
  add_test(NAME theme_colors_generated COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/scripts/ui/gen_theme_colors.py
                                                --check)
else()
  message(WARNING "No Python 3 interpreter: the view_includes and theme_colors_generated checks (scripts/check/check_view_includes.py, scripts/ui/gen_theme_colors.py --check) are not registered with ctest.")
endif()
