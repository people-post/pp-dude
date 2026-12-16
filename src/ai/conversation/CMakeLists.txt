pp_browser_add_lib_library(pp_dude_ai_conversation
  SOURCES
    Conversation.cpp
    SlidingWindowContextPolicy.cpp
    ThreadCompactionService.cpp
    ThreadContextPolicy.cpp
    TurnCoordinator.cpp
    UserMessageFormatter.cpp
  PUBLIC_LIBS
    pp_dude_ai
    pp_dude_config
    pp_dude_platform
    CURL::libcurl)

pp_add_test_subdirectory(tests)
