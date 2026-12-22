# This tree's capabilities above pp-cpp-core's five (base, product, people, payment, net; projects/capability-repos
# CR027) and pp-cpp-comms' eleven modules (cmake/PpCppComms.cmake, CR030), for a build of capabilities without the app
# (capabilities/CMakeLists.txt): what each builds on (DESIGN § Target; check_capability_edges.py holds this table to its
# own), their order, and what such a build adds for them. The modules' table is pp-cpp-comms' own (its PpComms.cmake).
# Included after cmake/PpCppComms.cmake and before pp-cpp-core's cmake/PpCapabilitiesRoot.cmake, which builds them.
set(PP_CAPABILITY_BELOW_social base people)
set(PP_CAPABILITY_BELOW_broadcast base people payment net content delivery peer_rpc media live)
# After core's five, in the order a capability's targets need the ones below it defined first (src/CMakeLists.txt's).
set(PP_CAPABILITY_ORDER_EXTRA ${PP_COMMS_MODULES} social broadcast)
get_filename_component(PP_CAPABILITIES_DIR "${CMAKE_CURRENT_LIST_DIR}/../modules" ABSOLUTE)
set(PP_CAPABILITIES_APP_MODULES PpBrowserCapabilitiesBuild)
