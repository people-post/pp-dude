include(PpBrowserWarnings)

# RmlEscape.h, the escape for markup built in C++ (app side, header only). It joins the view module.
add_library(pp_common_ui INTERFACE)
target_include_directories(pp_common_ui INTERFACE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(pp_common_ui INTERFACE pp_core_base)

pp_add_test_subdirectory(tests)
