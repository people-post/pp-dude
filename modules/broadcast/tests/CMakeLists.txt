# The signed formats' frozen vectors (release-compatibility SIGNED_FORMATS § 2.9, § 6) are pp-specs'.
pp_browser_add_lib_folder_tests(
  pp_broadcast
  pp_broadcast_test
  PRIVATE_DEFINITIONS
    PP_BROADCAST_JOIN_TICKET_VECTORS_PATH="${PP_SPECS_VECTORS_DIR}/broadcast_join_ticket_vectors.json"
    PP_PEER_ANNOUNCE_TIP_VECTORS_PATH="${PP_SPECS_VECTORS_DIR}/peer_announce_tip_vectors.json")
