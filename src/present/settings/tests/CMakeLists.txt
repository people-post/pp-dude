pp_browser_add_feature_folder_tests(
  pp_dude_present_settings
  pp_browser_feature_settings_test
  PRIVATE_DEFINITIONS
    PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
    PP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  LINK_LIBS pp_content_testing)
