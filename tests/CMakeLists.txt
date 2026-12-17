# The screens' tests: a screen's view, its presenter and the product together, against the whole app (pp_feature),
# with the app's assets and catalogs. A test of one module alone lives in that module's tests/
# (docs/architecture/SRC_LAYOUT.md § Tests).
pp_pin_source_dir(pp-cpp-mesh _pp_mesh_dir) # the live paths a call's legs run on (send_path_io_lock_wiring_test)
pp_browser_add_feature_folder_tests(
  pp_feature
  pp_dude_screens_test
  EXTRA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/SourceAssets.cpp # every test on the source tree's assets
  LINK_LIBS pp_core_net_testing qrcodegen
  PRIVATE_DEFINITIONS
    PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
    PP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    PP_CPP_CORE_SOURCE_DIR="${PP_CPP_CORE_DIR}" # source pins of core's files (cmake/PpCore.cmake)
    PP_CPP_COMMS_SOURCE_DIR="${PP_CPP_COMMS_DIR}" # and of the comms modules' (cmake/PpCppComms.cmake)
    PP_CPP_MESH_SOURCE_DIR="${_pp_mesh_dir}") # and of the mesh's (its pin, cmake/PpPins.cmake)

include(pp_lib_rmlui)
pp_browser_link_rmlui_core(pp_dude_screens_test)

# font_weights_test.cpp uses the HarfBuzz font engine the app uses (and looks at its glyphs).
target_include_directories(pp_dude_screens_test PRIVATE ${PP_LIB_UI_ROOT}/src ${PP_LIB_UI_ROOT}/src/font/harfbuzz)
