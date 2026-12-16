# The social module (projects/capability-repos CR022; docs/architecture/SRC_LAYOUT.md): public posts — per-device lanes
# of signed, hash-chained entries, head statements, the post store's port and the device's writer. Never above
# messaging (CR009). It uses people and the base below it; keys come from callers. Includes read "social/…", namespace
# pp::social (cpp-source-layout CS001, CS006). It stays a separate module so that it can leave this repository in one
# move.
pp_dude_module(social)

# Posts keep their data in the profile's SQLite (the app's storage fills IPostStore), which headless configures do not
# build.
if(NOT PP_HEADLESS)
  pp_browser_add_lib_library(pp_social
    SOURCES
      PostAuthor.cpp
      PostBodies.cpp
      PostEntry.cpp
      IPostStore.cpp
    PUBLIC_LIBS
      pp_core_crypto
      sodium)

  if(PP_BUILD_TESTS)
    # Posts in memory: test binaries only, never linked into the app.
    pp_browser_add_lib_library(pp_social_testing
      SOURCES
        testing/InMemoryPostStore.cpp
      PUBLIC_LIBS
        pp_social)
    pp_add_test_subdirectory(tests)
  endif()
endif()
