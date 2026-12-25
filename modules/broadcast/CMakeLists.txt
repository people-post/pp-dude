# The broadcast module (projects/capability-repos CR003, CR022; docs/architecture/SRC_LAYOUT.md): live broadcast — join
# tickets, viewer ladders, relay media, the RPC codec and the signed peer-announce feed (this folder), and the hub, the
# viewer and broadcaster workflows and their services on the mesh (hub/). A sibling of calls on the same neutral
# layers; calls never names it. Includes read "broadcast/…", namespace pp::broadcast (cpp-source-layout CS001, CS006).
# It stays a separate module so that it can leave this repository in one move. Its targets link only what they name.
pp_dude_module(broadcast)

if(NOT PP_HEADLESS)
  # Live broadcast: join tickets, viewer ladders, relay media, the broadcast RPC codec, and the signed peer-announce
  # feed that advertises programs (projects/peer-scoped-broadcast/).
  pp_browser_add_lib_library(pp_broadcast
    SOURCES
      AnnounceNotificationInbox.cpp
      AnnounceOverlayReply.cpp
      BroadcastJoinTicket.cpp
      BroadcastSignedJson.cpp
      BroadcastLadderLogic.cpp
      BroadcastMedia.cpp
      BroadcastRpcCodec.cpp
      BroadcastViewerLadder.cpp
      PeerAnnounceCodec.cpp
      PeerAnnounceFeed.cpp
      PeerAnnounceKeyResolve.cpp
      PeerAnnouncePublisher.cpp
      PeerAnnounceRpcCodec.cpp
    PUBLIC_LIBS
      pp_mesh_types
      pp_core_people_types
      pp_delivery_types
      pp_live_types
      pp_live
      pp_core_error
      pp_core_crypto
      sodium)

  # The hub (media-client-layers L001 / B008): sibling of calls — viewer and broadcaster. Shares only neutral layers
  # (pp-cpp-mesh reach + media_relay attach, media's pipelines and device leases, live's seat request:
  # live/transport's LiveRelayAttach); never links pp_calls_hub.
  pp_browser_add_feature_library(pp_broadcast_hub
    SOURCES
      hub/AmpBroadcastRpcClient.cpp
      hub/AmpBroadcastTransport.cpp
      hub/AmpPeerAnnounceTransport.cpp
      hub/BroadcastRpc.cpp
      hub/BroadcastServices.cpp
      hub/BroadcastHub.cpp
      hub/BroadcasterWorkflow.cpp
      hub/BroadcastViewerWorkflow.cpp
    PUBLIC_LIBS
      pp_amp_link
      pp_media
      pp_delivery
      pp_peer_rpc
      pp_broadcast
      pp_live_transport
      pp_mesh
      pp_core_runtime
      pp_core_runtime_app)

  pp_add_test_subdirectory(tests)
  pp_add_test_subdirectory(hub/tests)
endif()
