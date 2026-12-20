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
    # A compiler cache hashes the flags, not the list's text (ccache 4.7 gave a changed list's objects from the cache,
    # unfiltered): the text's hash, as a define, makes a changed list rebuild what it covers.
    set(ignorelist "${CMAKE_CURRENT_LIST_DIR}/sanitizer-ignorelist.txt")
    file(SHA256 "${ignorelist}" ignorelist_hash)
    string(SUBSTRING "${ignorelist_hash}" 0 16 ignorelist_hash)
    list(APPEND flags "-fsanitize-ignorelist=${ignorelist}" "-DPP_SANITIZER_IGNORELIST_SHA=${ignorelist_hash}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ignorelist}")
  else()
    message(STATUS "pp-dude: sanitizer-ignorelist.txt is Clang only: GCC also reports the library entries it lists")
  endif()
  add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:${flags}>")
  add_link_options("-fsanitize=${PP_SANITIZE}")
  message(STATUS "pp-dude: sanitizers ${PP_SANITIZE} (every target from here on, libraries included)")
endfunction()

pp_configure_sanitizers()
