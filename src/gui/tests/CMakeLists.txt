# The mascot look pack: its rules, its cache and fetch, and the pack check command (scripts/mascot/pack_mascot.py).
pp_browser_add_feature_folder_tests(
  pp_gui
  pp_browser_gui_test
  LINK_LIBS pp_core_net_testing
  PRIVATE_DEFINITIONS
    PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
    PP_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

include(pp_lib_rmlui)
pp_browser_link_rmlui_core(pp_browser_gui_test)

# mascot_pack_test.cpp runs scripts/mascot/pack_mascot.py, which checks with the app's own rules through this command.
if(TARGET pp_mascot_pack_check)
  add_dependencies(pp_browser_gui_test pp_mascot_pack_check)
  target_compile_definitions(pp_browser_gui_test PRIVATE PP_MASCOT_PACK_CHECK="$<TARGET_FILE:pp_mascot_pack_check>")
endif()
