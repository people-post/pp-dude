# The hub's tests, and its golden traces on live's deterministic simulator (pp_live_testing, live-sessions S2) in
# live_traces/ (PP_UPDATE_LIVE_TRACES=1 rewrites them).
pp_browser_add_feature_folder_tests(
  pp_broadcast_hub
  pp_broadcast_hub_test
  PRIVATE_DEFINITIONS PP_LIVE_TRACES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/live_traces"
  LINK_LIBS pp_core_crypto pp_mesh_testing pp_live_testing)
