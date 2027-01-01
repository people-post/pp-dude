# The app's storage (projects/capability-repos CR024): the profile database — profile.db and the per-thread files,
# their schema and migrations, at-rest encryption — and the SQLite implementations of the capabilities' store ports.
# Capabilities ship ideas and in-memory stores; only the app links this.
pp_browser_add_lib_library(pp_dude_storage
  SOURCES
    ConversationSummaryCodec.cpp
    OperatorKeyStore.cpp
    ProfileAccountFiles.cpp
    ProfileStorage.cpp
    SqliteCallMediaKeyStore.cpp
    SqliteCallSessionStore.cpp
    SqliteChatDbLadders.cpp
    SqliteChatStoreGate.cpp
    SqliteControlLaneSeenStore.cpp
    SqliteGroupInviteLinkStore.cpp
    SqliteGroupMissedStore.cpp
    SqliteGroupRosterStore.cpp
    SqliteMigrations.cpp
    SqliteObjectIndex.cpp
    SqliteOwedCopyStore.cpp
    SqlitePeerCardStore.cpp
    SqlitePeerSessionStore.cpp
    SqlitePostStore.cpp
    SqliteRelayGrantStore.cpp
    SqliteThreadDb.cpp
    SqliteThreadLocalPrefsStore.cpp
    SqliteThreadMentionsStore.cpp
    SqliteThreadSchema.cpp
    SqliteThreadStore.cpp
    SyncStateCodec.cpp
    TranscriptBodyCodec.cpp
    TranscriptCipher.cpp
  PUBLIC_LIBS
    pp_conversation
    pp_messaging
    pp_calls
    pp_social
    pp_content
    pp_delivery
    pp_core_crypto
    pp_dude_platform_core
    pp_core_error
    sodium
    SQLite::SQLite3)

pp_add_test_subdirectory(tests)
