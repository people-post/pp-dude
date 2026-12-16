pp_browser_add_lib_folder_tests(
  pp_social
  pp_social_test
  LINK_LIBS pp_social_testing
  PRIVATE_DEFINITIONS
    PP_POST_VECTORS_PATH="${PP_SPECS_VECTORS_DIR}/post_vectors.json")
