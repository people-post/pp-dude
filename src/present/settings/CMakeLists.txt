pp_browser_add_feature_library(pp_dude_present_settings
  SOURCES
    AboutSettingsSection.cpp
    AppearanceSettingsSection.cpp
    BackendChoices.cpp
    BackendServiceEntries.cpp
    CasLibraryCommands.cpp
    IntegrationsSettingsSection.cpp
    LegalTexts.cpp
    LlmSettingsSection.cpp
    NetworkSettingsSection.cpp
    MyRelays.cpp
    NodeClaim.cpp
    NodeRelays.cpp
    RelayPayment.cpp
    OwnDevices.cpp
    ProfileSettingsSection.cpp
    ReachabilityNudge.cpp
    SecuritySettingsSection.cpp
    SettingsCasLibrary.cpp
    SettingsController.cpp
    SettingsLicences.cpp
    SettingsMyRelays.cpp
    SettingsNodeRelays.cpp
    SettingsOwnDevices.cpp
    SettingsProfileActions.cpp
    SettingsRelayPayment.cpp
    SettingsSecurityActions.cpp
    StorageManagerController.cpp
    UiPerfTestController.cpp
    SettingsLogic.cpp
    SettingsPages.cpp
    SettingsSections.cpp
    SettingsTools.cpp
    StorageManagerModel.cpp
    StorageSettingsSection.cpp
    ThirdPartyNotices.cpp
    SupportThread.cpp
    VersionTapCounter.cpp
  PUBLIC_LIBS
    pp_dude_view
    pp_dude_present # AccountGate, ErrorText
    pp_dude_present_document
    pp_messaging_attachments
    pp_messaging
    pp_content
    pp_core_net
    pp_dude_storage)

# A development desktop build reads its assets from the source tree, while the licences file the configure joined is in
# the build folder (cmake/ThirdPartyNotices.cmake): the licences page reads it from there.
if(NOT PP_PACKAGED_BUILD AND NOT PP_IS_MOBILE AND PP_THIRD_PARTY_NOTICES_FILE)
  set_source_files_properties(SettingsLicences.cpp PROPERTIES
    COMPILE_DEFINITIONS "PP_THIRD_PARTY_NOTICES_FILE=\"${PP_THIRD_PARTY_NOTICES_FILE}\"")
endif()

pp_add_test_subdirectory(tests)
