# AssetIO / IAssetLocator / DesktopAssetLocator live in platform_core so i18n
# and pp-node never need pp_dude_platform (SDL / RmlUi). Desktop AssetIO
# is ifstream-only; mobile packaged reads use SDL (linked onto core below).
set(_pp_platform_core_sources
  PickedFileName.cpp
  RemoveEachFile.cpp
  SavedFileCopy.cpp
  ICredentialStore.cpp
  EnvCredentialStore.cpp
  os/OsBrokenPipe_Posix.cpp
  os/OsProcess_Posix.cpp
  os/OsLocaleTags.cpp
  os/KeychainStatus.cpp
  AssetIO.cpp
  IAssetLocator.cpp
  DesktopAssetLocator.cpp
)

set(_pp_platform_gui_sources
  AndroidAssetLocator.cpp
  AndroidPathProvider.cpp
  AppEventHooks.cpp
  CallPushAge.cpp
  CallSystemUi.cpp
  DesktopLocalNotifier.cpp
  desktop/LocalNotifierActivation.cpp
  ILocalNotifier.cpp
  InboxArrivals.cpp
  IncomingLink.cpp
  IosAssetLocator.cpp
  IosPathProvider.cpp
  MobileWindowSizing.cpp
  NetworkConnectivity.cpp
  NetworkMonitor.cpp
  PowerMonitor.cpp
  PlatformEarlyInit.cpp
  PlatformLifecycleEvents.cpp
  ScreenAwake.cpp
  TouchFingers.cpp
  AiImagePrep.cpp
  ClipboardAttachments.cpp
  ClipboardFiles.cpp
  PastedFiles.cpp
  ImageEncode.cpp
  ImageSampleAffine.cpp
  PictureDecode.cpp
  ProfileIconImagePrep.cpp
  VideoPosterExtractor_Common.cpp
  PlatformLogSink.cpp
  PlatformOpenUrl.cpp
  PlatformHooks.cpp
  PlatformStartupHints.cpp
  PlatformUserHints.cpp
  PushWakeJni.cpp
  SdlAssetFileInterface.cpp
  WindowIcon.cpp
  AndroidLocalNotifier.cpp
  AndroidPushDeviceRegistrar.cpp
  AndroidSystemChrome.cpp
)

# The platform's TLS trust for curl is a base mechanism: foundation/tls (CR015).
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources IosBackupExclusion_Ios.mm)
endif()

# Uninstall-surviving blob store (OsSecureBlobStore, behind common/SecureBlobStore.h): iOS Keychain; Android a
# Keystore-sealed no-backup file (PpSecureBlob.java, API 28+); else a stub.
list(APPEND _pp_platform_core_sources OsSecureBlobStore.cpp)
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources os/OsSecureBlob_Ios.mm)
elseif(PP_IS_ANDROID)
  list(APPEND _pp_platform_core_sources os/OsSecureBlob_Android.cpp)
else()
  list(APPEND _pp_platform_core_sources os/OsSecureBlob_Default.cpp)
endif()

# Protected-data state + the PIN grace clock (#21): iOS UIKit / sysctl / mach; Android KeyguardManager /
# ACTION_USER_PRESENT / BOOT_COUNT / CLOCK_BOOTTIME; a stub elsewhere (macOS, Windows, Linux).
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources os/OsProtectedData_Ios.mm)
elseif(PP_IS_ANDROID)
  list(APPEND _pp_platform_core_sources os/OsProtectedData_Android.cpp)
else()
  list(APPEND _pp_platform_core_sources os/OsProtectedData_Default.cpp)
endif()

# Whether the app is on screen now (PIN grace window: only the foreground extends it): iOS asks UIKit; Android
# MainActivity (onStart..onStop); else true.
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources os/OsAppState_Ios.mm)
elseif(PP_IS_ANDROID)
  list(APPEND _pp_platform_core_sources os/OsAppState_Android.cpp)
else()
  list(APPEND _pp_platform_core_sources os/OsAppState_Default.cpp)
endif()

# A sound the app plays: whether it goes on off screen, and its output going away (headphones pulled out): iOS asks
# AVAudioSession; Android's SDL pauses sound off screen; desktops play on.
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources os/OsSoundOutput_Ios.mm)
else()
  list(APPEND _pp_platform_core_sources os/OsSoundOutput_Default.cpp)
endif()

# The pasteboard's change count (a copy seen without reading the pasteboard): iOS UIPasteboard; none elsewhere.
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources os/OsClipboardCount_Ios.mm)
else()
  list(APPEND _pp_platform_core_sources os/OsClipboardCount_Default.cpp)
endif()

# Developer builds' switches set from a computer (OsDebugFlag): Android system properties; false elsewhere.
if(PP_IS_ANDROID)
  list(APPEND _pp_platform_core_sources os/OsDebugFlag_Android.cpp)
else()
  list(APPEND _pp_platform_core_sources os/OsDebugFlag_Default.cpp)
endif()

# Which face / finger sensor the biometric unlock switch names (at-rest A014): iOS LocalAuthentication; else None.
if(PP_IS_IOS)
  list(APPEND _pp_platform_core_sources os/OsBiometry_Ios.mm)
else()
  list(APPEND _pp_platform_core_sources os/OsBiometry_Default.cpp)
endif()

if(PP_DESKTOP_OS STREQUAL "WIN32")
  list(APPEND _pp_platform_core_sources
    os/OsBrokenPipe_Win32.cpp
    os/OsProcess_Win32.cpp
    os/OsLocale_Win32.cpp
    os/OsDeviceName_Win32.cpp
    os/OsDownloadMark_Win32.cpp
    os/OsFolderName_Default.cpp
    os/OsThreadStackDump_Default.cpp
  )
  list(APPEND _pp_platform_gui_sources
    desktop/LocalNotifier_Win32.cpp
    desktop/WindowCorners_Win32.cpp
    NetworkMonitor_Win32.cpp
    PowerMonitor_Default.cpp
    VideoPosterExtractor_Win32.cpp
    ImageThumbnail_Default.cpp
    PlatformShare_Default.cpp
    PlatformShareImage_Default.cpp
    PlatformShareFile_Default.cpp
    NativeFileDialog_Default.cpp
    ClipboardFiles_Win32.cpp
    CameraCapture_Default.cpp
    PlatformOpenFile.cpp
    PlatformNotificationSettings_Default.cpp
    LocalNetworkAccess_Default.cpp
    PlatformAppBadge_Default.cpp
    DeviceScreenState_Default.cpp
    DeviceRinger_Default.cpp
    OneShotSound_Default.cpp
    ProximityScreenOff_Default.cpp
    PlatformScreenBrightness_Default.cpp
  )
elseif(PP_DESKTOP_OS STREQUAL "DARWIN")
  list(APPEND _pp_platform_core_sources
    os/OsLocale_Darwin.mm
    os/OsDeviceName_Darwin.mm
    os/OsThreadStackDump_Darwin.cpp
  )
  if(PP_IS_IOS)
    list(APPEND _pp_platform_core_sources os/OsDownloadMark_Default.cpp os/OsFolderName_Default.cpp)
  else()
    list(APPEND _pp_platform_core_sources os/OsDownloadMark_Darwin.cpp os/OsFolderName_Darwin.mm)
  endif()
  list(APPEND _pp_platform_gui_sources
    desktop/LocalNotifier_Darwin.mm
    desktop/WindowChrome_Darwin.mm
    desktop/WindowCorners_Default.cpp
    NetworkMonitor_Darwin.mm
    PowerMonitor_Darwin.mm
    ImageThumbnail_Darwin.mm
  )
  if(NOT PP_IS_IOS)
    list(APPEND _pp_platform_gui_sources VideoPosterExtractor_Darwin.mm PlatformShare_Darwin.mm
         PlatformShareImage_Darwin.mm PlatformShareFile_Default.cpp
         NativeFileDialog_Default.cpp ClipboardFiles_Darwin.mm CameraCapture_Default.cpp PlatformOpenFile.cpp
         PlatformNotificationSettings_Default.cpp LocalNetworkAccess_Default.cpp PlatformAppBadge_Darwin.mm DeviceScreenState_Default.cpp
         DeviceRinger_Default.cpp OneShotSound_Default.cpp ProximityScreenOff_Default.cpp PlatformScreenBrightness_Default.cpp)
  else()
    # SDL3 has no iOS file dialog (its dummy backend answers "nothing picked" at once).
    list(APPEND _pp_platform_gui_sources VideoPosterExtractor_Default.cpp PlatformShare_Ios.mm
         PlatformShareImage_Ios.mm PlatformShareFile_Ios.mm
         NativeFileDialog_Ios.mm ClipboardFiles_Ios.cpp CameraCapture_Ios.mm PlatformOpenFile_Ios.mm PlatformNotificationSettings_Ios.mm LocalNetworkAccess_Ios.mm
         PlatformAppBadge_Ios.mm DeviceScreenState_Default.cpp DeviceRinger_Default.cpp OneShotSound_Ios.mm
         ProximityScreenOff_Ios.mm PlatformScreenBrightness_Ios.mm)
  endif()
else()
  list(APPEND _pp_platform_core_sources
    os/OsDownloadMark_Default.cpp
    os/OsFolderName_Default.cpp
    os/OsThreadStackDump_Linux.cpp
  )
  list(APPEND _pp_platform_gui_sources
    desktop/LocalNotifier_Linux.cpp
    desktop/WindowCorners_Default.cpp
    ImageThumbnail_Default.cpp
    VideoPosterExtractor_Default.cpp
    PlatformShare_Default.cpp
    PlatformShareImage_Default.cpp
    NativeFileDialog_Default.cpp
    ProximityScreenOff_Default.cpp
    PlatformScreenBrightness_Default.cpp
  )
  if(PP_IS_ANDROID)
    list(APPEND _pp_platform_core_sources os/OsLocale_Android.cpp os/OsDeviceName_Android.cpp)
  else()
    list(APPEND _pp_platform_core_sources os/OsLocale_Posix.cpp os/OsDeviceName_Posix.cpp)
  endif()
  if(NOT PP_IS_ANDROID)
    list(APPEND _pp_platform_gui_sources NetworkMonitor_Linux.cpp PowerMonitor_Default.cpp ClipboardFiles_Default.cpp CameraCapture_Default.cpp PlatformOpenFile.cpp
         PlatformShareFile_Default.cpp
         PlatformNotificationSettings_Default.cpp LocalNetworkAccess_Default.cpp PlatformAppBadge_Default.cpp
         DeviceScreenState_Default.cpp DeviceRinger_Default.cpp OneShotSound_Default.cpp)
  else()
    # A file:// address is refused by Android 7+ (FileUriExposedException): a FileProvider address instead.
    list(APPEND _pp_platform_gui_sources ClipboardFiles_Android.cpp CameraCapture_Android.cpp PlatformOpenFile_Android.cpp PlatformShareFile_Android.cpp
         PlatformNotificationSettings_Android.cpp LocalNetworkAccess_Default.cpp PlatformAppBadge_Android.cpp DeviceScreenState_Android.cpp
         DeviceRinger_Android.cpp OneShotSound_Android.cpp)
  endif()
endif()

# A short tap felt in the hand (Haptics.h): the phones' own feedback, nothing on desktops.
if(PP_IS_IOS)
  list(APPEND _pp_platform_gui_sources Haptics_Ios.mm)
elseif(PP_IS_ANDROID)
  list(APPEND _pp_platform_gui_sources Haptics_Android.cpp)
else()
  list(APPEND _pp_platform_gui_sources Haptics_Default.cpp)
endif()

# The app's headless-safe platform surface (assets, credentials, the OS helpers only the app uses) on top of the
# product capability's platform core (capabilities/product: backends, the platform, paths, log defaults; CR028).
# No RmlUi / desktop SDL — used by i18n and pp_dude_config.
pp_browser_add_foundation_library(pp_dude_platform_core
  SOURCES
    ${_pp_platform_core_sources}
  PUBLIC_LIBS
    CURL::libcurl
    pp_core_platform
)

# Mobile packaged AssetIO uses SDL_IOFromFile; pp-node is desktop-only so this
# does not widen the headless link surface.
if(PP_IS_MOBILE)
  if(NOT PP_BROWSER_SDL3_TARGET)
    message(FATAL_ERROR "pp_dude_platform_core: PP_BROWSER_SDL3_TARGET unset on mobile")
  endif()
  target_link_libraries(pp_dude_platform_core PUBLIC ${PP_BROWSER_SDL3_TARGET})
endif()

if(PP_HEADLESS)
  return()
endif()

# OBJCXX is enabled in the top-level project() for desktop Darwin (required so
# CMAKE_OBJCXX_COMPILE_OBJECT is set at generate time).

# Low-level UI host (window / RmlUi Backend / overlays) — same foundation band.
# lib/ui is product shell only (theme/catalogs). See PLATFORM_CODE.md.
set(_pp_platform_ui_sources
  ui/DesktopWindowChrome.cpp
  ui/DropCollector.cpp
  ui/PlatformNavigation.cpp
  ui/SdlAppEvents.cpp
  ui/TrayIcon.cpp
  ui/gl/MobileGlLifecycle.cpp
  ui/renderer/TextLoupeRenderer.cpp
  ui/renderer/CallVideoTileRenderer.cpp
  ui/renderer/ElementCallVideoTile.cpp
  ui/host/BrowserHost.cpp
  ui/host/EventLoopWake.cpp
  ui/host/TouchSimOverlay.cpp
)

include(pp_lib_rmlui)

pp_browser_add_foundation_library(pp_dude_platform
  SOURCES
    ${_pp_platform_gui_sources}
    ${_pp_platform_ui_sources}
  PUBLIC_LIBS
    pp_dude_platform_core
    pp_core_runtime_app
    pp_ui
    ui::core
    ${PP_BROWSER_SDL3_TARGET}
    ${PP_BROWSER_SDL3_IMAGE_TARGET})

target_compile_definitions(pp_dude_platform PUBLIC UI_SDL_VERSION_MAJOR=3)
if(UI_BACKEND_SIMULATE_TOUCH)
  target_compile_definitions(pp_dude_platform PUBLIC UI_BACKEND_SIMULATE_TOUCH)
endif()
if(PP_IS_IOS)
  # OpenGLES is deprecated on iOS 12+; we still use ES3 via SDL until Metal.
  target_compile_definitions(pp_dude_platform PRIVATE GLES_SILENCE_DEPRECATION=1)
endif()

# Unprefixed includes for host/overlays (CallVideoTileRenderer.h, etc.).
# Prefixed API: platform/ui/RmlUi_Backend.h, DesktopWindowChrome.h, …
# Include_GL3.h (glad) lives under pp-cpp-ui src/render/gl.
target_include_directories(pp_dude_platform PUBLIC
  ${PP_LIB_UI_INCLUDE}
  ${PP_LIB_UI_ROOT}/src/render/gl
  ${CMAKE_CURRENT_SOURCE_DIR}/ui
  ${CMAKE_CURRENT_SOURCE_DIR}/ui/gl
  ${CMAKE_CURRENT_SOURCE_DIR}/ui/renderer
  ${CMAKE_CURRENT_SOURCE_DIR}/ui/host
)

pp_browser_link_rmlui_svg_deps(pp_dude_platform)
if(UNIX AND NOT APPLE)
  target_link_libraries(pp_dude_platform PUBLIC ${CMAKE_DL_LIBS})
endif()
if(ANDROID)
  target_link_libraries(pp_dude_platform PUBLIC log GLESv3 EGL)
endif()

# iOS: curl uses BoringSSL (the SecTrust verify callback is foundation/tls's now, B8); the platform libs keep
# the same links for their own Keychain / curl users. BoringSSL by pp-cpp-crypto's own targets (ssl, crypto): a
# build-specific library claims no standard OpenSSL:: name (pp-specs cpp-source-layout CS015).
if(PP_IS_IOS)
  target_link_libraries(pp_dude_platform_core PUBLIC
    CURL::libcurl
    ssl
    crypto
    "-framework Security"
    "-framework CoreFoundation"
    "-framework Foundation"
    "-framework UIKit"
    "-framework LocalAuthentication")
  target_link_libraries(pp_dude_platform PUBLIC
    CURL::libcurl
    ssl
    crypto
    "-framework Security"
    "-framework CoreFoundation")
endif()

# macOS: OsLocale_Darwin.mm (platform_core, also linked by pp-node) needs Foundation; iOS adds it above.
if(PP_DESKTOP_OS STREQUAL "DARWIN" AND NOT PP_IS_IOS)
  # SystemConfiguration: OsDeviceName_Darwin.mm's computer name (non-blocking, unlike NSHost).
  target_link_libraries(pp_dude_platform_core PUBLIC "-framework Foundation" "-framework SystemConfiguration")
endif()

# Android: ApplyPlatformCurlSsl sets CURLOPT_CAPATH via curl.
if(PP_IS_ANDROID)
  target_sources(pp_dude_platform PRIVATE NetworkConnectivity_Android.cpp NetworkMonitor_Android.cpp
                 PowerMonitor_Android.cpp
                 StayConnectedService_Android.cpp
                 AndroidCallSystemUi.cpp SecureScreen_Android.cpp
                 OngoingCallService_Android.cpp)
  target_link_libraries(pp_dude_platform PUBLIC CURL::libcurl)
else()
  target_sources(pp_dude_platform PRIVATE StayConnectedService_Default.cpp OngoingCallService_Default.cpp)
  if(WIN32)
    target_sources(pp_dude_platform PRIVATE SecureScreen_Win32.cpp)
  elseif(APPLE AND NOT PP_IS_IOS)
    target_sources(pp_dude_platform PRIVATE SecureScreen_Darwin.mm)
  elseif(NOT PP_IS_IOS)
    target_sources(pp_dude_platform PRIVATE SecureScreen_Default.cpp)
  endif()
endif()

if(PP_IS_IOS)
  target_sources(pp_dude_platform PRIVATE
    NetworkConnectivity_Ios.mm
    IosPushDeviceRegistrar.mm
    IosLocalNotifier.mm
    IosApnsAppDelegate.mm
    IosKeyboards.mm
    SecureScreen_Ios.mm)
  if(PP_BROWSER_IOS_CALLKIT)
    target_sources(pp_dude_platform PRIVATE CallSystemUi_Ios.mm)
    target_compile_definitions(pp_dude_platform PRIVATE PP_IOS_CALLKIT=1)
    target_link_libraries(pp_dude_platform PUBLIC
      "-framework CallKit"
      "-framework PushKit"
      "-framework AVFoundation")
  endif()
  target_link_libraries(pp_dude_platform PUBLIC
    "-framework UserNotifications"
    "-framework UIKit"
    "-framework AudioToolbox"
    "-framework AVFoundation"
    "-framework PhotosUI"
    "-framework Photos"
    "-framework QuickLook"
    "-framework UniformTypeIdentifiers")
endif()

# The system's background refresh (BGTaskScheduler's app refresh task; DEV/PLAN-ios-background-fetch-and-receiving.md
# A): iOS only; elsewhere nothing is available.
if(PP_IS_IOS)
  target_sources(pp_dude_platform PRIVATE BackgroundRefresh_Ios.mm)
  target_link_libraries(pp_dude_platform PUBLIC "-framework BackgroundTasks")
else()
  target_sources(pp_dude_platform PRIVATE BackgroundRefresh_Default.cpp)
endif()

# Orientations the window may take (SDL_HINT_ORIENTATIONS): iOS asks the device idiom (iPad rotates, iPhone portrait).
if(PP_IS_IOS)
  target_sources(pp_dude_platform PRIVATE MobileOrientation_Ios.mm)
else()
  target_sources(pp_dude_platform PRIVATE MobileOrientation_Default.cpp)
endif()

# On-screen keyboard height: only iOS needs it (its safe area leaves the keyboard out). Whether the soft keyboard is
# up (SoftKeyboardShowing, for the Return key): iOS and Android; false elsewhere.
if(PP_IS_IOS)
  target_sources(pp_dude_platform PRIVATE ScreenKeyboard_Ios.mm)
elseif(PP_IS_ANDROID)
  target_sources(pp_dude_platform PRIVATE ScreenKeyboard_Android.cpp)
else()
  target_sources(pp_dude_platform PRIVATE ScreenKeyboard_Default.cpp)
endif()

# SDL's UIKit view vs its window (iPadOS 27 resizes the window) and the window-controls corner: only iOS.
if(PP_IS_IOS)
  target_sources(pp_dude_platform PRIVATE UikitWindowGeometry_Ios.mm)
else()
  target_sources(pp_dude_platform PRIVATE UikitWindowGeometry_Default.cpp)
endif()

# Desktop macOS: UNUserNotificationCenter for local banners.
if(PP_DESKTOP_OS STREQUAL "DARWIN" AND NOT PP_IS_IOS)
  target_link_libraries(pp_dude_platform PUBLIC
    "-framework AppKit"
    "-framework QuartzCore"
    "-framework UserNotifications"
    "-framework CoreServices"
    "-framework Foundation"
    "-framework AVFoundation"
    "-framework CoreMedia"
    "-framework CoreVideo"
    "-framework CoreGraphics")
endif()

if(PP_DESKTOP_OS STREQUAL "WIN32")
  target_link_libraries(pp_dude_platform PRIVATE mfplat mfreadwrite mfuuid iphlpapi ws2_32)
endif()

# NetworkMonitor_Darwin: NWPathMonitor (macOS and iOS). ImageThumbnail_Darwin: ImageIO downsampled decode.
if(PP_DESKTOP_OS STREQUAL "DARWIN")
  target_link_libraries(pp_dude_platform PUBLIC "-framework Network" "-framework ImageIO"
                        "-framework CoreGraphics" "-framework CoreFoundation")
endif()

# Desktop Linux: Freedesktop Notifications via libdbus-1; X11 raise uses libX11.
if(PP_DESKTOP_OS STREQUAL "LINUX" AND NOT PP_IS_ANDROID)
  find_package(PkgConfig REQUIRED)
  find_package(X11 REQUIRED)
  pkg_check_modules(PP_DBUS REQUIRED IMPORTED_TARGET dbus-1)
  target_link_libraries(pp_dude_platform PUBLIC PkgConfig::PP_DBUS X11::X11)
endif()

pp_add_test_subdirectory(tests)
