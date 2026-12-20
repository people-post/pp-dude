# Fuzz targets (projects/in-app-reader IR005): -DPP_FUZZ=ON builds a libFuzzer executable for each reader of untrusted
# input (Clang only). A target compiles its reader's sources in with -fsanitize=fuzzer, so libFuzzer is guided by their
# coverage; with PP_SANITIZE (CI's sanitizer job) they are under ASan and UBSan too.
#
# With tests on, each target's seed corpus runs once as a ctest test (`fuzz.<name>`): an input that once crashed a
# reader, added to its corpus, keeps it fixed. -DPP_FUZZ_SECONDS=<n> adds a run of n seconds per target
# (`fuzz.<name>.run`, new inputs kept under the build folder): CI's sanitizer job sets it. docs/ops/BUILD.md § Fuzzing.

option(PP_FUZZ "Build the libFuzzer targets of the readers of untrusted input (Clang only)" OFF)
set(PP_FUZZ_SECONDS 0 CACHE STRING "With PP_FUZZ and tests: seconds each target runs as a ctest test (0: corpus only)")

if(PP_FUZZ AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "PP_FUZZ needs Clang (libFuzzer)")
endif()

# pp_add_fuzz_target(<name> SOURCES <files...> [LIBS <targets...>] CORPUS <dir>)
# <name>'s sources hold LLVMFuzzerTestOneInput and the reader's own sources; LIBS are linked as they are.
function(pp_add_fuzz_target name)
  cmake_parse_arguments(FUZZ "" "CORPUS" "SOURCES;LIBS" ${ARGN})
  add_executable(${name} ${FUZZ_SOURCES})
  target_compile_options(${name} PRIVATE -fsanitize=fuzzer)
  target_link_options(${name} PRIVATE -fsanitize=fuzzer)
  target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/src")
  target_link_libraries(${name} PRIVATE ${FUZZ_LIBS})
  set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fuzz")
  if(NOT PP_BUILD_TESTS)
    return()
  endif()
  # A crash's input goes to the build folder's fuzz/ (libFuzzer prints it too, base64 for a small one).
  set(work "${CMAKE_BINARY_DIR}/fuzz")
  add_test(NAME fuzz.${name} COMMAND ${name} -runs=0 -artifact_prefix=${work}/ "${FUZZ_CORPUS}"
           WORKING_DIRECTORY "${work}")
  set_tests_properties(fuzz.${name} PROPERTIES LABELS fuzz)
  if(PP_FUZZ_SECONDS GREATER 0)
    file(MAKE_DIRECTORY "${work}/${name}.corpus")
    add_test(NAME fuzz.${name}.run
             COMMAND ${name} -max_total_time=${PP_FUZZ_SECONDS} -timeout=10 -rss_limit_mb=2048
                     -artifact_prefix=${work}/ "${work}/${name}.corpus" "${FUZZ_CORPUS}"
             WORKING_DIRECTORY "${work}")
    math(EXPR limit "${PP_FUZZ_SECONDS} * 2 + 60") # the run, the corpus read and the exit
    set_tests_properties(fuzz.${name}.run PROPERTIES LABELS fuzz TIMEOUT ${limit})
  endif()
endfunction()
