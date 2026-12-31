include(PpBrowserFeature)

# Document pages (document/): a file on a page of its own; settings' licences open in them.
add_subdirectory(document)

# The settings commands and models (settings/): what the settings pages show and what their rows do, GUI-free.
add_subdirectory(settings)

# The node screens (nodes/): Nodes, a node's page, add, price and Pay (projects/node-screens).
add_subdirectory(nodes)

# The app's presenters (projects/capability-repos CR019): what the chats list and the call screen show and what
# their buttons do, with no GUI types — the GUI renders them (gui/), pp-app-probe presses the same buttons.
# Capabilities expose facades; another app brings its own presenters.
pp_browser_add_feature_library(pp_dude_present
  SOURCES
    AccountGate.cpp
    AccountSyncState.cpp
    AiPictureSend.cpp
    AttachIntake.cpp
    AttachmentExit.cpp
    AttachmentPicks.cpp
    AttachmentRead.cpp
    AttachmentRetryNote.cpp
    AvatarCropOutput.cpp
    avatar/AvatarCropController.cpp
    picture/PictureViewerController.cpp
    picture/ProfilePhoto.cpp
    touch/SurfaceTouchSdl.cpp
    BlobQuotaRecoveryFlow.cpp
    CallBackOffer.cpp
    CallCardLine.cpp
    CallConnectStory.cpp
    CallController.cpp
    CallDemoScenes.cpp
    CallEndTonePlayer.cpp
    CallEndToneRule.cpp
    CallLocalHold.cpp
    CallMediaFrame.cpp
    CallMediaHintClock.cpp
    CallQualityText.cpp
    CallReconnectCapsule.cpp
    CallRingerOutput.cpp
    CallRingHandBack.cpp
    CallRingSteps.cpp
    CallStoryList.cpp
    CallStrangerRing.cpp
    CallWakePlaceholder.cpp
    CallPresenter.cpp
    CallSystemUiBridge.cpp
    CallUiAttachGuard.cpp
    chat/ActionNoticeText.cpp
    chat/AgentTurnController.cpp
    chat/AskAiPanel.cpp
    chat/ChatAiMode.cpp
    chat/ChatAiModeController.cpp
    chat/AskAiThreads.cpp
    chat/AttachDropPaste.cpp
    chat/AttachPickers.cpp
    chat/AttachmentSends.cpp
    chat/PictureSends.cpp
    chat/AttachmentDownloads.cpp
    chat/AttachmentOpener.cpp
    chat/ChatActionLabel.cpp
    chat/ChatController.cpp
    chat/ChatListCards.cpp
    chat/ChatSearch.cpp
    chat/ChatMentionPicker.cpp
    chat/ChatMenus.cpp
    chat/ChatPeerSheet.cpp
    chat/ChatThreadChrome.cpp
    chat/ChatTranscriptScroller.cpp
    chat/ChatWidgetHost.cpp
    chat/ChatWidgetStateBuilder.cpp
    chat/ContactCardFlow.cpp
    chat/DeliveryNoticeText.cpp
    chat/ForwardFlow.cpp
    chat/ForwardPreview.cpp
    chat/GroupInfoPage.cpp
    chat/GroupJoinPrompt.cpp
    chat/GroupLinkSheet.cpp
    chat/GroupLeaveSheet.cpp
    chat/HomeFeed.cpp
    chat/SessionRowDisplay.cpp
    chat/MessageFolds.cpp
    chat/MessagingReadyTasks.cpp
    chat/MessagingUpkeep.cpp
    chat/NewsReaderSheet.cpp
    chat/NodeChatCards.cpp
    chat/OutgoingAttachmentPrep.cpp
    chat/PendingUploadRows.cpp
    chat/PictureSendController.cpp
    chat/SendFailureFix.cpp
    chat/TranscriptRml.cpp
    chat/VoiceBubble.cpp
    chat/VoiceComposer.cpp
    chat/VoicePlayback.cpp
    chat/WorkingSetController.cpp
    ChatPresenter.cpp
    CardFileNote.cpp
    ChatsReceivingWatch.cpp
    ChatStoreRecovery.cpp
    ClientCompatController.cpp
    RelayWords.cpp
    contacts/ContactsController.cpp
    contacts/GroupMemberActions.cpp
    contacts/PeoplePickRows.cpp
    contacts/PeoplePickerController.cpp
    ContactCardShare.cpp
    DefaultPinMarker.cpp
    DeliveryNoticePlan.cpp
    EmojiRecents.cpp
    ErrorText.cpp
    GroupEventText.cpp
    GroupLinkText.cpp
    HomeBrief.cpp
    HomeToday.cpp
    InboxQuietWatch.cpp
    LinkDeviceText.cpp
    MessageEdit.cpp
    MessageForward.cpp
    MessageResend.cpp
    NewsReader.cpp
    NewCallGuard.cpp
    NodeUsers.cpp
    onboarding/OnboardingController.cpp
    PendingUpload.cpp
    PictureSendQueue.cpp
    PinGateController.cpp
    QrBrightness.cpp
    QrPng.cpp
    QrShownMetrics.cpp
    QuickReactions.cpp
    RecentEmojis.cpp
    scan/QrScanController.cpp
    SendMark.cpp
    shell/DeferredStartup.cpp
    shell/StatusbarText.cpp
    StrangerChat.cpp
    SupportAsk.cpp
    ThreadSearch.cpp
    ThreadSearchSession.cpp
    UpdatePrefs.cpp
    ViaNode.cpp
    VoiceSendQueue.cpp
  PUBLIC_LIBS
    pp_dude_view
    pp_dude_present_document
    pp_dude_scan
    pp_dude_platform
    pp_dude_ai_hub
    pp_dude_product
    pp_messaging_hub
    pp_calls_hub
    pp_calls_binding)
# The saved QR picture (QrPng.cpp) encodes with the same library as the view's QR code.
target_link_libraries(pp_dude_present PRIVATE qrcodegen)

# The view's system ports (view/ViewSystem.h) from i18n and platform: what pp_dude_view_system links in the app
# (src/view/CMakeLists.txt).
add_library(pp_dude_view_system_app STATIC ViewSystemFromApp.cpp ViewWindowFromApp.cpp)
pp_browser_own_include_root(_pp_own_root)
target_include_directories(pp_dude_view_system_app PUBLIC ${_pp_own_root})
target_link_libraries(pp_dude_view_system_app PRIVATE pp_dude_i18n pp_dude_platform pp_core_product)
pp_browser_apply_warnings(pp_dude_view_system_app)

pp_add_test_subdirectory(tests)
