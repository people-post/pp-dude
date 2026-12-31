# The app's feature-level composition (ProductStack): the mesh for the profile's role (ProductMesh,
# over domain/node), the conversations hub with calls and live broadcast as its participants, and
# messaging's AI tools. The one feature module that sees conversations, calls and broadcast, and
# where messaging meets AI (CR007) and the node role.
include(PpBrowserFeature)

pp_browser_add_feature_library(pp_dude_product
  SOURCES
    AddressDisclosurePolicy.cpp
    BriefLlmTokenRenewal.cpp
    BroadcastParticipant.cpp
    CallsParticipant.cpp
    DemoDataSeeder.cpp
    MakeCallFunctionalPorts.cpp
    MeshConnectivityWiring.cpp
    MeshNetworkReaction.cpp
    DeviceConditionsReporter.cpp
    MessagingParts.cpp
    MessagingPeoplePickerPorts.cpp
    MessagingTools.cpp
    OwnNodes.cpp
    HubSettingsProjection.cpp
    ProductMesh.cpp
    ProductOwners.cpp
    ProductStack.cpp
    SessionMesh.cpp
    UiDemoConfig.cpp
  PUBLIC_LIBS
    pp_messaging_hub
    pp_calls_hub
    pp_calls_binding
    pp_live_hub
    pp_broadcast_hub
    pp_dude_ai
    pp_node_hosting
    pp_dude_storage
    pp_dude_platform)

pp_add_test_subdirectory(tests)
