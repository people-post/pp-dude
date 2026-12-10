# Broadcast (media-client-layers L001 / B008): sibling of calls — viewer today, broadcaster in l5.
# Shares only neutral layers (pp-cpp-mesh reach + media_relay attach, lib/media pipelines and
# device leases, live's seat request: live/transport's LiveRelayAttach); never links pp_calls_hub.
pp_browser_add_feature_library(pp_feature_broadcast
  SOURCES
    AmpBroadcastRpcClient.cpp
    AmpBroadcastTransport.cpp
    AmpPeerAnnounceTransport.cpp
    BroadcastPortRpc.cpp
    BroadcastServices.cpp
    BroadcastHub.cpp
    BroadcasterWorkflow.cpp
    BroadcastViewerWorkflow.cpp
  PUBLIC_LIBS
    pp_amp_link
    pp_media
    pp_delivery
    pp_lib_broadcast
    pp_live_transport
    pp_mesh
    pp_core_runtime
    pp_core_runtime_app)

pp_add_test_subdirectory(tests)
