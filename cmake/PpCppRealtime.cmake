# pp-cpp-realtime (pp-specs programs/dependency-graph DG014): live and calls at their pin (cmake/PpPins.cmake), or from
# a checkout (-DPP_CPP_REALTIME_SOURCE_DIR=…, -DPP_SIBLINGS_DIR=..). It adds pp-cpp-media (devices, codecs; DG013) at
# this tree's pin of it. Fetched as files and never added as a project: its cmake/PpRealtime.cmake joins the module
# path, and src/CMakeLists.txt adds the modules (pp_realtime_add_modules). Their own tests stay in pp-cpp-realtime
# (PP_REALTIME_BUILD_TESTS off here); their testing/ kits build with this tree's tests, which the joins'
# (modules/calls_binding, modules/voice_binding) run on.
include_guard(GLOBAL)

pp_pin_make_available(pp-cpp-realtime FILES_ONLY)
pp_pin_source_dir(pp-cpp-realtime PP_CPP_REALTIME_DIR)
list(APPEND CMAKE_MODULE_PATH "${PP_CPP_REALTIME_DIR}/cmake")
include(PpRealtime)
