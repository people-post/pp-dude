# pp-cpp-comms (projects/capability-repos CR030): the comms modules — content, delivery, pricing, conversation,
# account, messaging, live, calls — at their pin (cmake/PpPins.cmake), or from a checkout
# (-DPP_CPP_COMMS_SOURCE_DIR=…, -DPP_SIBLINGS_DIR=..). It adds pp-cpp-media (media: devices, codecs; pp-specs DG013) at
# this tree's pin of it. Fetched as files and never added as a project: its
# cmake/PpComms.cmake joins the module path, and src/CMakeLists.txt adds the modules (pp_comms_add_modules). Their
# own tests stay in pp-cpp-comms (PP_COMMS_BUILD_TESTS off here); their testing/ kits build with this tree's tests.
include_guard(GLOBAL)

pp_pin_make_available(pp-cpp-comms FILES_ONLY)
pp_pin_source_dir(pp-cpp-comms PP_CPP_COMMS_DIR)
list(APPEND CMAKE_MODULE_PATH "${PP_CPP_COMMS_DIR}/cmake")
include(PpComms)
