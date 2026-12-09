# Source layers: common → foundation → lib → domain → feature → gui → app.
# Convenience INTERFACEs `pp_foundation` and `pp_base` = foundation + Amp + mesh + lib: the app's and its tools'
# (capabilities name what they link; check_capability_edges.py, CR016).
# pp-cpp-core's modules (headers "core/<module>/…"). The app's own foundation/ is on top of them.
set(_pp_core_modules types base error runtime diagnostics sockets tls crypto product people payment net)
foreach(_pp_mod IN LISTS _pp_core_modules)
  add_subdirectory(${PP_CPP_CORE_DIR}/src/core/${_pp_mod} ${CMAKE_BINARY_DIR}/core/${_pp_mod})
endforeach()
# common/PbrCompat.h and common/MeshAlias.h: the names pp::core used to declare in namespace pbr.
target_include_directories(pp_core_base PUBLIC "${CMAKE_SOURCE_DIR}/compat")
add_subdirectory(common/ui)
add_subdirectory(foundation)
# Capabilities moved out of src/ (projects/capability-repos CR022), in the capability order: people and net from
# pp-cpp-core (cmake/PpCore.cmake); the comms modules from pp-cpp-comms (cmake/PpCppComms.cmake, CR030); social and
# broadcast this tree's; node (folder hosting) from pp-node since pp-cpp-core v3.0.0 (CR031).
pp_comms_add_modules(${PP_COMMS_MODULES})
add_subdirectory(${CMAKE_SOURCE_DIR}/capabilities/social ${CMAKE_BINARY_DIR}/capabilities/social)
add_subdirectory(${CMAKE_SOURCE_DIR}/capabilities/broadcast ${CMAKE_BINARY_DIR}/capabilities/broadcast)
# pp-node's libraries (include/node/<folder>/, src/<folder>/), for the node built here and the app: hosting (what a
# node hosts for the mesh, capability node; pp_node_hosting) and its services.
include(PpNodeLibrary)
foreach(_pp_service hosting relay mailbox ledger)
  if(_pp_service STREQUAL "ledger" AND NOT PP_WITH_LEDGER)
    continue()
  endif()
  add_subdirectory(${PP_NODE_DIR}/src/${_pp_service} ${CMAKE_BINARY_DIR}/node/${_pp_service})
endforeach()
add_subdirectory(lib)

# Convenience INTERFACE: all foundation modules, the base's and the product's (not Amp — Amp is FetchContent lib).
add_library(pp_foundation INTERFACE)
target_link_libraries(pp_foundation INTERFACE
  pp_core_error
  pp_core_runtime
  pp_foundation_platform_core
  pp_core_tls
  pp_foundation_platform
  pp_foundation_data
  pp_core_diagnostics
  pp_foundation_i18n
  pp_core_crypto
  pp_crypto
  pp_core_base
  pp_core_product
)
if(TARGET pp_core_runtime_app)
  target_link_libraries(pp_foundation INTERFACE pp_core_runtime_app)
endif()

# Product-stack convenience (legacy name). Prefer linking specific pp_foundation_* /
# pp_lib_* / pp_amp_* / pp_mesh_* targets when a narrower dependency is enough.
add_library(pp_base INTERFACE)
target_link_libraries(pp_base INTERFACE
  pp_foundation
  pp_amp_l1
  pp_amp_l2
  pp_amp_l3
  pp_amp_link
  pp_mesh
  pp_lib
)

# Domain: capabilities composed from libs, shared by features (and pp-node / the probes).
add_subdirectory(domain)

if(NOT PP_HEADLESS)
  add_subdirectory(feature)
  add_subdirectory(gui)
endif()

if(PP_BUILD_TESTS)
  pp_browser_add_registered_tests()
endif()

add_subdirectory(app)
