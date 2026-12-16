# The app's licences file (pp-specs cpp-source-layout CS023 point 6): this repository's THIRD_PARTY_NOTICES.md joined
# with the THIRD_PARTY_NOTICES.md of every pinned repository the app is built from, each at the source this build
# compiles (its pinned tag, or the local checkout that replaces it). Written at configure time to
# ${PP_THIRD_PARTY_NOTICES_FILE}, which every package carries as assets/licenses/THIRD_PARTY_NOTICES.md and the app
# shows on Me → Help → Open-source licences (SettingsLicences).
#
# Each part starts with a marker line the app reads, then a heading naming the repository and its tag:
#   <!-- third-party-notices: pp-cpp-ui v0.9.3 -->
#   # pp-cpp-ui v0.9.3
#   <that repository's file, unchanged>
#
# Included from the top-level CMakeLists.txt after the pin list; the join runs once every library was added (a
# deferred call at the end of the top directory), so it sees every pin this build fetched.

include_guard(GLOBAL)

# Off only while some pinned repositories have no THIRD_PARTY_NOTICES.md yet: their part then says so instead of
# failing the configure. This option goes away once every pin carries its file (CS023's order: the libraries tag
# their files first, then the products pin them).
option(PP_THIRD_PARTY_NOTICES_REQUIRED
  "Fail the configure when a pinned repository has no THIRD_PARTY_NOTICES.md (temporary: goes away once every pin has one)"
  ON)

# Pins used only by the tests: nothing of theirs reaches a package, so their files are not joined. PpPins.cmake marks
# no pin as tests-only in data (pp_pin takes no such flag), hence this short list.
set(PP_THIRD_PARTY_NOTICES_TESTS_ONLY pp-specs)

# Where the generated assets go: the build folder by default; the Android build passes a folder Gradle packs into the
# APK's assets (android/app/build.gradle).
set(PP_GENERATED_ASSETS_DIR "${CMAKE_BINARY_DIR}/generated-assets" CACHE PATH
  "Folder for generated app assets (laid out as assets/); the Android build points it at Gradle's assets")
set(PP_THIRD_PARTY_NOTICES_FILE "${PP_GENERATED_ASSETS_DIR}/licenses/THIRD_PARTY_NOTICES.md")

function(_pp_third_party_notices_part out repo label text)
  set(${out} "<!-- third-party-notices: ${repo} ${label} -->\n# ${repo} ${label}\n\n${text}\n\n" PARENT_SCOPE)
endfunction()

function(pp_third_party_notices_assemble)
  set(_own "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md")
  if(NOT EXISTS "${_own}")
    message(FATAL_ERROR "${PROJECT_NAME}: no THIRD_PARTY_NOTICES.md at the repository's root (pp-specs CS023)")
  endif()
  file(READ "${_own}" _text)
  set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_own}")
  _pp_third_party_notices_part(_joined "${PROJECT_NAME}" "${PP_RELEASE_VERSION}" "${_text}")

  get_property(_pins GLOBAL PROPERTY PP_PINS)
  set(_missing "")
  set(_joined_names "")
  foreach(_name IN LISTS _pins)
    if(_name IN_LIST PP_THIRD_PARTY_NOTICES_TESTS_ONLY)
      continue()
    endif()
    pp_pin_source_dir("${_name}" _src)
    if(NOT _src)
      # Pinned by a list but never added to this build: none of its code is in the app.
      continue()
    endif()
    pp_pin_prefix("${_name}" _p)
    set(_label "${${_p}_GIT_TAG}")
    cmake_path(IS_PREFIX FETCHCONTENT_BASE_DIR "${_src}" NORMALIZE _fetched)
    if(NOT _fetched)
      string(APPEND _label " (local checkout)")
    endif()
    set(_file "${_src}/THIRD_PARTY_NOTICES.md")
    if(EXISTS "${_file}")
      file(READ "${_file}" _text)
      set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_file}")
    else()
      list(APPEND _missing "${_name} ${_label}")
      set(_text "${_name} ${_label} has no THIRD_PARTY_NOTICES.md: the third-party components it carries are not listed here.")
    endif()
    _pp_third_party_notices_part(_part "${_name}" "${_label}" "${_text}")
    string(APPEND _joined "${_part}")
    list(APPEND _joined_names "${_name}")
  endforeach()

  if(_missing)
    list(JOIN _missing ", " _missing_text)
    if(PP_THIRD_PARTY_NOTICES_REQUIRED)
      message(FATAL_ERROR
        "${PROJECT_NAME}: these pinned repositories have no THIRD_PARTY_NOTICES.md: ${_missing_text}.\n"
        "  The app ships every pin's notices (pp-specs cpp-source-layout CS023): pin a release that has the file. "
        "Until every library has one, -DPP_THIRD_PARTY_NOTICES_REQUIRED=OFF builds with a note in its place.")
    endif()
    message(WARNING "${PROJECT_NAME}: no THIRD_PARTY_NOTICES.md in ${_missing_text}; the licences file says so")
  endif()

  # Written only when it changed: an unchanged file keeps its time, so nothing that copies it runs again. The Android
  # build configures once per ABI into the same folder; the parts are the same, so the copies agree.
  set(_staged "${CMAKE_BINARY_DIR}/third_party_notices.md")
  file(WRITE "${_staged}" "${_joined}")
  get_filename_component(_dir "${PP_THIRD_PARTY_NOTICES_FILE}" DIRECTORY)
  file(MAKE_DIRECTORY "${_dir}")
  file(COPY_FILE "${_staged}" "${PP_THIRD_PARTY_NOTICES_FILE}" ONLY_IF_DIFFERENT)
  list(JOIN _joined_names ", " _joined_text)
  message(STATUS "${PROJECT_NAME}: licences file ${PP_THIRD_PARTY_NOTICES_FILE} (this repository, ${_joined_text})")
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL pp_third_party_notices_assemble)
