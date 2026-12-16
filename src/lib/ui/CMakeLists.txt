# Product shell peer (theme, catalogs, input, chat widget types).
# Window host / RmlUi Backend / overlays live in foundation/platform/ui/.

pp_browser_add_lib_library(pp_lib_ui
  SOURCES
    CalendarHelper.cpp
    CallConflictCopy.cpp
    ChatFormHelper.cpp
    ChatWidgetConfigBuilders.cpp
    ContextMenuHost.cpp
    EmojiCatalog.cpp
    FrameTimeStats.cpp
    InputCoordinator.cpp
    NameIndex.cpp
    QrSvg.cpp
    RmlVariantHelpers.cpp
    ShellInterruption.cpp
    ShellLayout.cpp
    Theme.cpp
    UiEditSession.cpp
    ViewCatalog.cpp
  PUBLIC_LIBS
    ui::core)

# The view's system ports (ViewSystem.h): declared here, defined by the target of that name the build provides.
target_link_libraries(pp_lib_ui INTERFACE pp_dude_view_system)

target_link_libraries(pp_lib_ui PRIVATE qrcodegen)

pp_add_test_subdirectory(tests)
