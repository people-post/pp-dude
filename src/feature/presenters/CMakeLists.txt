# The app's presenters (projects/capability-repos CR019): what the chats list and the call screen show and what
# their buttons do, with no GUI types — the GUI renders them (gui/), pp-app-probe presses the same buttons.
# Capabilities expose facades; another app brings its own presenters.
pp_browser_add_feature_library(pp_feature_presenters
  SOURCES
    AccountSyncState.cpp
    AiPictureSend.cpp
    AttachIntake.cpp
    AttachmentExit.cpp
    AttachmentPicks.cpp
    AttachmentRetryNote.cpp
    AvatarCropFrame.cpp
    CallBackOffer.cpp
    CallCardLine.cpp
    CallConnectStory.cpp
    CallEndToneRule.cpp
    CallLocalHold.cpp
    CallMediaFrame.cpp
    CallMediaHintClock.cpp
    CallQualityText.cpp
    CallReconnectCapsule.cpp
    CallRingerOutput.cpp
    CallRingHandBack.cpp
    CallRingSteps.cpp
    CallStepScroll.cpp
    CallStoryList.cpp
    CallStrangerRing.cpp
    CallWakePlaceholder.cpp
    CallPresenter.cpp
    CallSystemUiBridge.cpp
    CallUiAttachGuard.cpp
    ChatPresenter.cpp
    ChatsReceivingWatch.cpp
    ContactCardShare.cpp
    CropFingerOwnership.cpp
    CropGestureAccumulator.cpp
    DeliveryNoticePlan.cpp
    GroupEventText.cpp
    GroupLinkText.cpp
    HomeBrief.cpp
    HomeToday.cpp
    InboxQuietWatch.cpp
    MessageEdit.cpp
    MessageForward.cpp
    MessageResend.cpp
    NewsReader.cpp
    NewCallGuard.cpp
    PendingUpload.cpp
    PictureSendQueue.cpp
    QuickReactions.cpp
    RecentEmojis.cpp
    SendMark.cpp
    StrangerChat.cpp
    SupportAsk.cpp
    ThreadSearch.cpp
    ThreadSearchSession.cpp
    TwoFingerGesture.cpp
    ViaNode.cpp
    VoiceSendQueue.cpp
  PUBLIC_LIBS
    pp_messaging_hub
    pp_calls_hub)

# The view's system ports (lib/ui/ViewSystem.h) from i18n and platform; the view names this target, the app's
# build defines it here.
add_library(pp_dude_view_system STATIC ViewSystemFromApp.cpp)
pp_browser_own_include_root(_pp_own_root)
target_include_directories(pp_dude_view_system PUBLIC ${_pp_own_root})
target_link_libraries(pp_dude_view_system PRIVATE pp_dude_i18n pp_dude_platform)
pp_browser_apply_warnings(pp_dude_view_system)

pp_add_test_subdirectory(tests)
