include(GoogleTest)
include(PpBrowserCapability) # PP_CORE_ROOT
include(PpCoreTesting) # pp_capability_add_test

# googletest is pp-cpp-third-party's (pp-specs cpp-source-layout CS020), at its pin: that library's module alone, with
# gmock, against the shared CRT on Windows. Skipped when the build has one already (CS015).
function(pp_browser_enable_googletest)
  if(TARGET GTest::gtest)
    return()
  endif()
  pp_pin_make_available(pp-cpp-third-party FILES_ONLY)
  pp_pin_source_dir(pp-cpp-third-party _pp_third_party)
  include("${_pp_third_party}/cmake/PpThirdPartyGoogletest.cmake")
  if(NOT TARGET GTest::gtest)
    message(FATAL_ERROR "pp-browser: no googletest (GTest::gtest) after adding pp-cpp-third-party")
  endif()
endfunction()

function(pp_browser_register_tests)
  foreach(subdir ${ARGN})
    set_property(GLOBAL APPEND PROPERTY PP_REGISTERED_TEST_DIRS
      "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}")
  endforeach()
endfunction()

function(pp_browser_add_registered_tests)
  get_property(_pp_test_dirs GLOBAL PROPERTY PP_REGISTERED_TEST_DIRS)
  foreach(_abs ${_pp_test_dirs})
    file(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}" "${_abs}")
    add_subdirectory("${_rel}")
  endforeach()
endfunction()

function(pp_browser_add_gtest executable_target)
  set(one_value_args WORKING_DIRECTORY)
  cmake_parse_arguments(PP_GTEST "" "${one_value_args}" "" ${ARGN})

  set(_pp_labels "")
  if(PP_CAPABILITY)
    set(_pp_labels PROPERTIES LABELS "capability:${PP_CAPABILITY}")
    pp_capability_add_test(${executable_target}) # its pp_capability_<name>_tests (CS009)
  endif()
  if(NOT WIN32 AND NOT CMAKE_CROSSCOMPILING)
    set_property(TARGET ${executable_target} PROPERTY CROSSCOMPILING_EMULATOR
      "${PP_CORE_ROOT}/scripts/test/private_tmp.sh")
  endif()
  if(PP_GTEST_WORKING_DIRECTORY)
    gtest_discover_tests(
      ${executable_target}
      DISCOVERY_MODE PRE_TEST
      WORKING_DIRECTORY ${PP_GTEST_WORKING_DIRECTORY}
      ${_pp_labels})
  else()
    gtest_discover_tests(
      ${executable_target}
      DISCOVERY_MODE PRE_TEST
      ${_pp_labels})
  endif()
endfunction()
