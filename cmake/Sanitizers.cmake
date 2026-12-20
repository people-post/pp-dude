# Sanitizer builds: -DPP_SANITIZE=address,undefined (any -fsanitize= list; GCC or Clang, not MSVC).
#
# Loaded after project() and before the pins, so every library fetched after it (pp-cpp-*, pp-node's library,
# third-party code) is instrumented too: a use-after-free between the app and a library shows on both sides, and the
# libraries' own bugs show (pp-cpp-ui v0.9.2/v0.9.3, pp-cpp-sdl v1.1.1 came from such a run). pp-node's standalone
# binaries (an ExternalProject, labs only) are not.
#
# UB stops the test that hit it (-fno-sanitize-recover); an ASan report always does. CI's `sanitizers` job runs ctest
# on this build; docs/ops/BUILD.md § Sanitizer builds says how to run it locally.

set(PP_SANITIZE "" CACHE STRING "Sanitizers to build with, e.g. address,undefined (empty: none)")

function(pp_configure_sanitizers)
  if(PP_SANITIZE STREQUAL "")
    return()
  endif()
  if(MSVC)
    message(FATAL_ERROR "PP_SANITIZE is for GCC and Clang builds")
  endif()
  set(flags "-fsanitize=${PP_SANITIZE}" -fno-omit-frame-pointer)
  if(PP_SANITIZE MATCHES "undefined")
    list(APPEND flags -fno-sanitize-recover=undefined)
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # Code outside this repo whose reports are with its owner (sanitizer-ignorelist.txt says what, and until when).
    # A compiler cache hashes the list's path, not its text, so a changed list could come back from the cache unfiltered
    # (ccache 4.7 and 4.9 did). The build reads a copy named by the text's hash: a changed list is a new path, which
    # rebuilds what it covers. Not a define: ccache's preprocessor mode leaves out -D, and an unused one changes nothing.
    set(ignorelist "${CMAKE_CURRENT_LIST_DIR}/sanitizer-ignorelist.txt")
    file(SHA256 "${ignorelist}" ignorelist_hash)
    string(SUBSTRING "${ignorelist_hash}" 0 16 ignorelist_hash)
    set(ignorelist_copy "${CMAKE_BINARY_DIR}/sanitizer-ignorelist-${ignorelist_hash}.txt")
    configure_file("${ignorelist}" "${ignorelist_copy}" COPYONLY)
    list(APPEND flags "-fsanitize-ignorelist=${ignorelist_copy}")
  else()
    message(STATUS "pp-dude: sanitizer-ignorelist.txt is Clang only: GCC also reports the library entries it lists")
  endif()
  add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:${flags}>")
  add_link_options("-fsanitize=${PP_SANITIZE}")
  message(STATUS "pp-dude: sanitizers ${PP_SANITIZE} (every target from here on, libraries included)")
endfunction()

pp_configure_sanitizers()
