# This tree's own vendored code (third_party/) and pp-cpp-third-party's SQLite and qrcodegen, after pp-cpp-core's curl
# and zlib (cmake/PpCoreDependencies.cmake).
include_guard(GLOBAL)
include(Progress)
include(PpCore) # PP_BROWSER_ROOT
include(PpCoreDependencies)

set(PP_THIRD_PARTY_DIR "${PP_BROWSER_ROOT}/third_party")

function(pp_require_vendored name)
  if(NOT EXISTS "${PP_THIRD_PARTY_DIR}/${name}/CMakeLists.txt")
    message(FATAL_ERROR
      "Missing vendored dependency '${name}' under third_party/.\n"
      "  Run: ./scripts/vendor/vendor_import.sh")
  endif()
endfunction()

# Always required for pp-node and the GUI app.
# JSON document tree comes from FetchContent pp-cpp-common (Value/Object).
# libsodium + ML-KEM/ML-DSA + BoringSSL come from FetchContent pp-cpp-crypto (pinned tag).

# GUI / AI / messaging / A-V — not needed for headless pp-node.
# FreeType / HarfBuzz / LunaSVG come from pp-cpp-ui, SDL3 / SDL3_image from pp-cpp-sdl.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# SQLite: the app's chat storage (lib/storage) and, headless too, the relay's store (capabilities/relay). It is
# pp-cpp-third-party's (pp-specs cpp-source-layout CS020), at its pin: only that library's module, so its options are
# the ones the format of databases on users' devices was made with. Skipped when the build has one already (CS015):
# pp-node's capabilities add the same module.
if(NOT TARGET SQLite::SQLite3 AND NOT TARGET sqlite3)
  pp_pin_make_available(pp-cpp-third-party FILES_ONLY)
  pp_pin_source_dir(pp-cpp-third-party _pp_third_party)
  include("${_pp_third_party}/cmake/PpThirdPartySqlite.cmake")
  unset(_pp_third_party)
endif()
if(NOT TARGET SQLite::SQLite3)
  message(FATAL_ERROR "pp-browser: no SQLite (SQLite::SQLite3) after adding pp-cpp-third-party")
endif()

if(PP_HEADLESS)
  pp_configure_status("Headless deps ready (pp-cpp-core's curl, pp-cpp-third-party's zlib and SQLite); skipping GUI third_party")
  return()
endif()

# --- GUI / full-app third_party below ---

# FreeType / HarfBuzz / LunaSVG (+ zlib/libpng for CBDT) come from pp-cpp-ui.

# QR Code generator (the QR codes the app shows): pp-cpp-third-party's (Project Nayuki's, unpatched), its module alone
# from the pin as SQLite's above. Neither it nor quirc has a standard CMake name, so each is guarded on its plain target
# (CS015): a build that has one already keeps it.
if(NOT TARGET qrcodegen)
  pp_pin_make_available(pp-cpp-third-party FILES_ONLY)
  pp_pin_source_dir(pp-cpp-third-party _pp_third_party)
  include("${_pp_third_party}/cmake/PpThirdPartyQrcodegen.cmake")
  unset(_pp_third_party)
endif()
if(NOT TARGET qrcodegen)
  message(FATAL_ERROR "pp-browser: no qrcodegen after adding pp-cpp-third-party")
endif()

# QR camera decoder (ISC; pinned vendored C sources).
if(NOT TARGET quirc)
  pp_require_vendored(quirc)
  add_subdirectory("${PP_THIRD_PARTY_DIR}/quirc"
                   "${CMAKE_BINARY_DIR}/third_party/quirc" EXCLUDE_FROM_ALL)
endif()

# Opus is pp-cpp-third-party's, added by pp-cpp-media, which pp-cpp-comms adds (cmake/PpCppComms.cmake).

# SDL3 + SDL3_image are pp-cpp-sdl's (CS022), added through pp-cpp-ui (included after this file for non-headless);
# cmake/PpCppUi.cmake sets PP_BROWSER_SDL3_*.

if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
  find_package(PkgConfig QUIET)
  set(_pp_pulse_ok FALSE)
  set(_pp_alsa_ok FALSE)
  if(PkgConfig_FOUND)
    pkg_check_modules(PP_SDL_PULSE QUIET libpulse)
    pkg_check_modules(PP_SDL_ALSA QUIET alsa)
    if(PP_SDL_PULSE_FOUND)
      set(_pp_pulse_ok TRUE)
    endif()
    if(PP_SDL_ALSA_FOUND)
      set(_pp_alsa_ok TRUE)
    endif()
  endif()
  if(NOT _pp_pulse_ok OR NOT _pp_alsa_ok)
    message(WARNING
      "Linux A/V calls need PulseAudio + ALSA development packages for real mic/speaker.\n"
      "  Without them SDL falls back to dummy audio (no capture/playback).\n"
      "  Debian/Ubuntu: sudo apt install libpulse-dev libasound2-dev\n"
      "  Then reconfigure; if drivers stay dummy: rm -rf build/_deps/pp_cpp_sdl-build/sdl3 && cmake -B build -S .")
  else()
    message(STATUS "pp-browser: SDL audio backends — PulseAudio + ALSA (dev packages found)")
  endif()
endif()

pp_configure_status("All third_party dependencies ready (SDL via PpCppUi next)")
