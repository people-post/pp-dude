# pp-node (people-post/pp-node; projects/capability-repos CR027, CR028): the headless node — apps/node, its add-on
# and ledger capabilities (capabilities/relay, capabilities/mailbox, capabilities/ledger) and the cmake helpers they
# build with (PpNodeServices, PpLedger, the UI-free and link checks). Fetched at its pin (cmake/PpPins.cmake) or from a
# checkout (-DPP_NODE_SOURCE_DIR=…, -DPP_SIBLINGS_DIR=..), never added as a project: this tree adds its folders itself
# (src/CMakeLists.txt, src/app/CMakeLists.txt), so pp-node and its tools build here for the labs and the app's probes,
# under build/src/app/node as before. Its cmake/ joins the module path after this tree's and pp-cpp-core's.
include_guard(GLOBAL)
include(PpPins)
pp_pin_make_available(pp-node FILES_ONLY)
pp_pin_source_dir(pp-node PP_NODE_DIR)
list(APPEND CMAKE_MODULE_PATH "${PP_NODE_DIR}/cmake")

# pp-node's own folder (CR028): pp-node, pp-node-plus and their tests, for the labs and the app's probes (pp-node ships
# on its own train, not in the app's packages). On MSVC it builds for Windows 10 rather than the app's Windows 7
# (_WIN32_WINNT in CMakeLists.txt): pp-cpp-core's HTTP server (cpp-httplib, which pp-node's server links) refuses
# anything older, and pp-node's own builds use the SDK default (Windows 10). The app's targets keep Windows 7.
function(pp_add_node_app)
  set(_binary_dir "${CMAKE_BINARY_DIR}/src/app/node")
  if(NOT MSVC)
    add_subdirectory("${PP_NODE_DIR}/src/app" "${_binary_dir}")
    return()
  endif()
  get_directory_property(_app_definitions COMPILE_DEFINITIONS)
  set(_node_definitions ${_app_definitions})
  list(TRANSFORM _node_definitions REPLACE "^_WIN32_WINNT=.*$" "_WIN32_WINNT=0x0A00")
  set_directory_properties(PROPERTIES COMPILE_DEFINITIONS "${_node_definitions}") # what the new folder inherits
  add_subdirectory("${PP_NODE_DIR}/src/app" "${_binary_dir}")
  set_directory_properties(PROPERTIES COMPILE_DEFINITIONS "${_app_definitions}")
endfunction()
