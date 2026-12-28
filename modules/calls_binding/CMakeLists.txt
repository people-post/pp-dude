# The calls_binding module: calls' own ports (pp-cpp-realtime) bound to the records (pp-cpp-comms), the one module that
# knows both (pp-specs programs/dependency-graph DG011, DG014: it came from pp-cpp-comms v0.95.0). It turns the one's
# words into the other's and holds no rule: not of a call, and not of money (pricing's). It uses calls' vocabulary and
# ports, never calls' hub/. The product links it beside pp_calls_hub. Includes read "calls_binding/…".
pp_dude_module(calls_binding)

if(NOT PP_HEADLESS)
  pp_browser_add_lib_library(pp_calls_binding
    SOURCES
      CallBilling.cpp
      CallChats.cpp
      CallControlFamily.cpp
      CallDelivery.cpp
      CallMessages.cpp
      CallWords.cpp
    PUBLIC_LIBS
      pp_calls
      pp_pricing
      pp_delivery_types
      pp_conversation_types)
  # A word added to one side and not turned into the other's fails the build whatever the warning options.
  if(MSVC)
    set_source_files_properties(CallWords.cpp PROPERTIES COMPILE_OPTIONS "/we4062")
  else()
    set_source_files_properties(CallWords.cpp PROPERTIES COMPILE_OPTIONS "-Werror=switch")
  endif()
  pp_add_test_subdirectory(tests)
endif()
