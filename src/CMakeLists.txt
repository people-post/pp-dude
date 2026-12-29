# Source layers: common → foundation → lib → domain → feature → gui → app.
# Convenience INTERFACEs `pp_foundation` and `pp_base` = foundation + Amp + mesh + lib: the app's and its tools'
# (capabilities name what they link; check_capability_edges.py, CR016).
# pp-cpp-core's modules (headers "core/<module>/…"). The app's own foundation/ is on top of them.
set(_pp_core_modules types base error runtime diagnostics sockets tls crypto product directory people payment net)
foreach(_pp_mod IN LISTS _pp_core_modules)
  add_subdirectory(${PP_CPP_CORE_DIR}/src/core/${_pp_mod} ${CMAKE_BINARY_DIR}/core/${_pp_mod})
endforeach()
# common/PbrCompat.h and common/MeshAlias.h: the names pp::core used to declare in namespace pbr.
target_include_directories(pp_core_base PUBLIC "${CMAKE_SOURCE_DIR}/compat")
# The app's own modules (docs/architecture/SRC_LAYOUT.md), in the layout's order.
add_subdirectory(platform)
add_subdirectory(i18n)
add_subdirectory(config)
# Capabilities moved out of src/ (projects/capability-repos CR022), in the capability order: people and net from
# pp-cpp-core (cmake/PpCore.cmake); the records' modules from pp-cpp-comms (cmake/PpCppComms.cmake, CR030); live and
# calls from pp-cpp-realtime (cmake/PpCppRealtime.cmake); the joins between them, social and broadcast this tree's
# (pp-specs DG014); node (folder hosting) from pp-node since pp-cpp-core v3.0.0 (CR031).
pp_comms_add_modules(${PP_COMMS_MODULES})
pp_realtime_add_modules(${PP_REALTIME_MODULES})
add_subdirectory(${CMAKE_SOURCE_DIR}/modules/calls_binding ${CMAKE_BINARY_DIR}/modules/calls_binding)
add_subdirectory(${CMAKE_SOURCE_DIR}/modules/voice_binding ${CMAKE_BINARY_DIR}/modules/voice_binding)
add_subdirectory(${CMAKE_SOURCE_DIR}/modules/social ${CMAKE_BINARY_DIR}/modules/social)
add_subdirectory(${CMAKE_SOURCE_DIR}/modules/broadcast ${CMAKE_BINARY_DIR}/modules/broadcast)
# pp-node's hosting library (include/node/hosting/, src/hosting/; pp_node_hosting): what a node hosts for the mesh, the
# one pp-node library the app links (pp-specs mesh-node-boundary MB008). pp-node itself builds from its own root
# (cmake/PpNode.cmake).
include(PpNodeLibrary)
add_subdirectory(${PP_NODE_DIR}/src/hosting ${CMAKE_BINARY_DIR}/node/hosting)
# The app's modules above the capabilities (docs/architecture/SRC_LAYOUT.md), in the layout's order.
if(NOT PP_HEADLESS)
  # The view: the pure UI, on pp-cpp-ui and pp-cpp-common alone (its fence).
  add_subdirectory(view)
  # The app's storage: the profile database and the SQLite stores behind the capabilities' ports (CR024).
  add_subdirectory(storage)
  # QR scanning for the scan feature, on the media capability's camera.
  add_subdirectory(scan)
  # The AI: the shell's planner, its clients and tools (lib level), and its sessions (hub/).
  add_subdirectory(ai)
  # The product: the composition of the modules for the profile's role (ProductStack); never the view.
  add_subdirectory(product)
  # Fills the view from the product: the presenters and the settings commands.
  add_subdirectory(present)
endif()
add_subdirectory(lib)

# Convenience INTERFACE: all foundation modules, the base's and the product's (not Amp — Amp is FetchContent lib).
add_library(pp_foundation INTERFACE)
target_link_libraries(pp_foundation INTERFACE
  pp_core_error
  pp_core_runtime
  pp_dude_platform_core
  pp_core_tls
  pp_dude_platform
  pp_dude_config
  pp_core_diagnostics
  pp_dude_i18n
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
  # Everything the GUI and the app compose: the hubs, the product, present and the view (pp_feature links it all for
  # the app, the probes and the helpers' tests; cmake/PpBrowserFeature.cmake).
  add_library(pp_feature INTERFACE)
  target_link_libraries(pp_feature INTERFACE
    pp_dude_present_settings
    pp_dude_present_nodes
    pp_dude_present_document
    pp_dude_ai_hub
    pp_live_hub
    pp_calls_hub
    pp_broadcast_hub
    pp_messaging_hub
    pp_dude_product
    pp_dude_present
    pp_domain
    pp_dude_view
    ui::core
    CURL::libcurl
    Threads::Threads)
  add_subdirectory(gui)
endif()

if(PP_BUILD_TESTS)
  pp_browser_add_registered_tests()
endif()

add_subdirectory(app)
