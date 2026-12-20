pp_browser_add_feature_folder_tests(
  pp_dude_present_document
  pp_browser_feature_document_test
  PRIVATE_DEFINITIONS
    PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
  LINK_LIBS
    ZLIB::ZLIB)
