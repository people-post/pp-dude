# This tree's capabilities above pp-cpp-core's five (base, product, people, payment, net; projects/capability-repos
# CR027), pp-cpp-comms' modules (cmake/PpCppComms.cmake, CR030) and pp-cpp-realtime's (cmake/PpCppRealtime.cmake,
# pp-specs DG014), for a build of capabilities without the app (modules/CMakeLists.txt): what each builds on (DESIGN §
# Target; check_capability_edges.py holds this table to its own), their order, and what such a build adds for them. The
# modules' tables are their repositories' own (PpComms.cmake, PpRealtime.cmake). Included after those two and before
# pp-cpp-core's cmake/PpCapabilitiesRoot.cmake, which builds them.
set(PP_CAPABILITY_BELOW_social base people)
set(PP_CAPABILITY_BELOW_broadcast base people payment net content delivery peer_rpc media live)
# The joins (pp-specs DG014): what each binds, and what that builds on.
set(PP_CAPABILITY_BELOW_calls_binding base people payment net content delivery pricing conversation media live calls)
set(PP_CAPABILITY_BELOW_voice_binding base people payment net content delivery pricing conversation account media
    messaging)
# After core's five, in the order a capability's targets need the ones below it defined first (src/CMakeLists.txt's).
set(PP_CAPABILITY_ORDER_EXTRA ${PP_COMMS_MODULES} ${PP_REALTIME_MODULES} calls_binding voice_binding social broadcast)
get_filename_component(PP_CAPABILITIES_DIR "${CMAKE_CURRENT_LIST_DIR}/../modules" ABSOLUTE)
set(PP_CAPABILITIES_APP_MODULES PpBrowserCapabilitiesBuild)
