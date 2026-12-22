pp_browser_add_feature_folder_tests(
  pp_dude_present_nodes
  pp_browser_feature_nodes_test
  PRIVATE_DEFINITIONS
    PP_BROWSER_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
    PP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  LINK_LIBS)
