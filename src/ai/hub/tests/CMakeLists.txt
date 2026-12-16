pp_browser_add_feature_folder_tests(
  pp_dude_ai_hub
  pp_browser_feature_ai_test
  PRIVATE_DEFINITIONS
    PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
  LINK_LIBS
    sodium)
