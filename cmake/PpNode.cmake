# pp-node (people-post/pp-node; projects/capability-repos CR027, CR028): the headless node. The app links its hosting
# library only (pp_node_hosting, src/CMakeLists.txt); its cmake/ joins the module path after this tree's and
# pp-cpp-core's. Fetched at its pin (cmake/PpPins.cmake) or from a checkout (-DPP_NODE_SOURCE_DIR=…,
# -DPP_SIBLINGS_DIR=..).
include_guard(GLOBAL)
include(PpPins)
include(ExternalProject)
pp_pin_make_available(pp-node FILES_ONLY)
pp_pin_source_dir(pp-node PP_NODE_DIR)
list(APPEND CMAKE_MODULE_PATH "${PP_NODE_DIR}/cmake")

# The binaries the labs and the app's probes run beside: pp-node, pp-node-plus and their tools.
set(PP_NODE_STANDALONE_TARGETS pp-node pp-node-plus pp-node-probe pp-node-load)

# pp-node built from its own root at the pin (pp-specs mesh-node-boundary MB008): its own project in build/pp-node, tests
# off, with this build's compilers, type and caches; its binaries are copied into build/src/app/node, beside the app's
# probes, where the labs look (and the lab's node image takes them from there). Not part of the default build: the labs
# ask for it (`--target pp-node-standalone`). pp-node builds its binaries on Linux and macOS only (PP_NODE_BUILD_APPS=OFF
# on Windows in its own CI), so there is no such target on Windows.
#
# It builds on this tree's set (pp-specs DG012 6): each repository its own list pins that this tree pins too is passed
# at this tree's tag (-D<PREFIX>_GIT_TAG, which wins over its list), so the node the labs run is the node the app's set
# makes; one only pp-node pins (pp-ledger) stays at pp-node's own pin, as in a proof.
function(pp_add_node_standalone)
  if(WIN32 OR TARGET pp-node-standalone)
    return()
  endif()
  set(_out "${CMAKE_BINARY_DIR}/src/app/node")
  set(_args
      -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
      -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
      -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
      -DPP_NODE_BUILD_TESTS=OFF
      -DPP_NODE_BUILD_LAB=OFF)
  # This tree's own list, as scripts/check/check_node_set.py reads it: not every pin this configure saw, which takes in
  # the lists of the libraries it builds.
  file(STRINGS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PpPins.cmake" _our_pins REGEX "^pp_pin\\(")
  set(_ours)
  foreach(_line IN LISTS _our_pins)
    if(_line MATCHES "^pp_pin\\(([a-z0-9-]+)")
      list(APPEND _ours "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  file(STRINGS "${PP_NODE_DIR}/cmake/PpPins.cmake" _node_pins REGEX "^pp_pin\\(")
  foreach(_line IN LISTS _node_pins)
    if(_line MATCHES "^pp_pin\\(([a-z0-9-]+)" AND CMAKE_MATCH_1 IN_LIST _ours)
      pp_pin_prefix("${CMAKE_MATCH_1}" _p)
      list(APPEND _args "-D${_p}_GIT_TAG=${${_p}_GIT_TAG}")
    endif()
  endforeach()
  foreach(_var CMAKE_C_COMPILER_LAUNCHER CMAKE_CXX_COMPILER_LAUNCHER CMAKE_OSX_ARCHITECTURES
               CMAKE_OSX_DEPLOYMENT_TARGET PP_COMPILER_CACHE PP_FETCH_CACHE PP_SIBLINGS_DIR)
    if(DEFINED ${_var} AND NOT "${${_var}}" STREQUAL "")
      list(APPEND _args "-D${_var}=${${_var}}")
    endif()
  endforeach()
  set(_copy)
  # The build's third-party notices go with the binaries: pp-node writes them beside its binaries
  # (its cmake/PpNodeNotices.cmake), and its image takes them from there (packaging/pp-node/Dockerfile).
  foreach(_file IN LISTS PP_NODE_STANDALONE_TARGETS ITEMS THIRD_PARTY_NOTICES.md)
    list(APPEND _copy COMMAND ${CMAKE_COMMAND} -E copy_if_different "<BINARY_DIR>/src/app/node/${_file}" "${_out}/")
  endforeach()
  ExternalProject_Add(pp-node-standalone
    SOURCE_DIR "${PP_NODE_DIR}"
    BINARY_DIR "${CMAKE_BINARY_DIR}/pp-node"
    CMAKE_ARGS ${_args}
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target ${PP_NODE_STANDALONE_TARGETS}
    INSTALL_COMMAND ${CMAKE_COMMAND} -E make_directory "${_out}" ${_copy}
    BUILD_ALWAYS ON
    EXCLUDE_FROM_ALL ON
    USES_TERMINAL_BUILD ON)
endfunction()
