cmake_minimum_required(VERSION 3.21)
project(velaplayer VERSION 3.2.60 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)   # (here: whisper.cpp's Metal code needs them, and languages must be enabled at the top)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Multimedia Svg Network ShaderTools)
find_package(Qt6 COMPONENTS CorePrivate QUIET)   # #163 (QZipReader): its own package from Qt 6.9 on (the Flatpak's KDE runtime); part of Core in 6.8
find_package(Qt6 6.8 COMPONENTS TextToSpeech)   # #138 (subtitles read aloud): optional, ReadAloud.qml is loaded only when there
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(vlcr
  src/main.cpp
  src/settings.cpp src/settings.h
  src/windowframe.cpp src/windowframe.h
  src/crashlog.cpp src/crashlog.h
  src/vlcplayer.cpp src/vlcplayer.h
  src/library.cpp src/library.h
  src/frames.cpp src/frames.h
  src/keyfilter.cpp src/keyfilter.h
  src/subtitles.cpp src/subtitles.h
  src/i18n.cpp src/i18n.h
  src/system.cpp src/system.h
  src/android.cpp src/android.h
  src/store.cpp src/store.h
  src/livesubs.cpp src/livesubs.h src/subsync.cpp src/subsync.h
  src/converter.cpp src/converter.h
  src/extensions.cpp src/extensions.h
  src/ytdlp.cpp src/ytdlp.h src/webrelay.cpp src/webrelay.h src/vsync.cpp src/vsync.h
  src/channels.cpp src/channels.h src/jsonmerge.h
)
set_source_files_properties(qml/Theme.qml qml/SettingsSearch.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(vlcr
  URI VLCR
  VERSION 1.0
  QML_FILES
    qml/Main.qml qml/ConvertApp.qml qml/ConvertWindow.qml qml/Theme.qml qml/SettingsSearch.qml qml/Icons.js qml/Lib.js
    qml/library/Rail.qml qml/library/SidePanel.qml qml/library/Browser.qml qml/library/Card.qml qml/library/ListRow.qml qml/library/ChannelsView.qml
    qml/player/Playback.qml qml/player/PlayerView.qml qml/player/ControlBar.qml qml/player/SeekBar.qml qml/player/SpeedPopup.qml
    qml/player/MiniPlayer.qml qml/player/PhoneMiniBar.qml qml/player/PhoneControls.qml qml/player/PipWindow.qml qml/player/PixelCat.qml
    qml/player/Subtitles.qml qml/player/SubtitleView.qml qml/player/LyricsView.qml qml/player/ReadAloud.qml
    qml/dialogs/Ask.qml qml/dialogs/NewPlaylist.qml qml/dialogs/Convert.qml qml/dialogs/Network.qml qml/dialogs/Login.qml qml/dialogs/AddChannels.qml qml/dialogs/MediaInfo.qml qml/dialogs/Bookmarks.qml qml/dialogs/SearchSubs.qml
    qml/controls/T.qml qml/controls/Icon.qml qml/controls/IconButton.qml qml/controls/Button.qml
    qml/controls/Toggle.qml qml/controls/Segmented.qml qml/controls/Swatches.qml qml/controls/Slider.qml
    qml/controls/Tip.qml qml/controls/EditMenu.qml qml/player/StatsPanel.qml
    qml/controls/TextField.qml qml/controls/Select.qml qml/controls/ColorField.qml
    qml/controls/SettingRow.qml qml/controls/Section.qml qml/controls/Note.qml qml/controls/Collapse.qml
    qml/controls/MenuBackground.qml qml/controls/MenuItem.qml qml/controls/ContextMenu.qml
    qml/controls/DialogBox.qml qml/controls/ScrollBar.qml qml/controls/WheelScroll.qml
    qml/pages/SettingsWindow.qml qml/pages/InterfacePage.qml qml/pages/ComponentsPage.qml
    qml/pages/GeneralPage.qml qml/pages/PrivacyPage.qml qml/pages/ControlsPage.qml qml/pages/PlaybackPage.qml
    qml/pages/VideoPage.qml qml/pages/AudioPage.qml qml/pages/SubtitlesPage.qml qml/pages/LibraryPage.qml
    qml/pages/NetworkPage.qml qml/pages/PerformancePage.qml qml/pages/RecordingPage.qml qml/pages/ExtensionsPage.qml
    qml/pages/AboutPage.qml qml/pages/EffectRows.qml qml/pages/VSlider.qml qml/pages/FontSelect.qml qml/pages/Effects.js
    qml/controls/KeyCaps.qml qml/controls/FolderRow.qml qml/controls/LinkButton.qml
    qml/player/QuickPanel.qml qml/player/QueuePanel.qml qml/player/Engine.qml qml/UpdateBanner.qml qml/Onboarding.qml qml/dialogs/OsAccount.qml qml/dialogs/OsKeep.qml qml/dialogs/Shortcuts.qml qml/dialogs/WhatsNew.qml qml/dialogs/ProDialog.qml qml/controls/ProLock.qml qml/controls/ProCard.qml
  RESOURCES
    src/defaults.json assets/icon.png assets/meow.wav CHANGELOG.md
    lang/de.json lang/es.json lang/fr.json lang/it.json lang/nl.json lang/pl.json lang/pt.json
)
qt_add_shaders(vlcr "shaders"
  PREFIX "/"
  FILES shaders/videofx.frag shaders/view360.frag shaders/upscale.frag shaders/rcas.frag
)
target_include_directories(vlcr PRIVATE src)
target_compile_definitions(vlcr PRIVATE VLCR_VERSION="${PROJECT_VERSION}")   # the version lives here only
# Android's version code: 3.1.0 → 3010000, plus a build number for more uploads of one version (ANDROID_BUILD)
if(NOT DEFINED VLCR_BUILD)
  set(VLCR_BUILD 0)
endif()
math(EXPR VLCR_VERSION_CODE "(${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}) * 100 + ${VLCR_BUILD}")
target_link_libraries(vlcr PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Svg Qt6::Network Qt6::CorePrivate)   # (CorePrivate: QZipReader for extensions, #163)
if(TARGET Qt6::TextToSpeech)
  target_link_libraries(vlcr PRIVATE Qt6::TextToSpeech)   # (so the module and its voices are deployed with the app)
endif()
# #132: live subtitles with whisper.cpp (MIT), built in (static by default; dynamic ggml backends on Linux with GPU so
# packages still start without Vulkan); for processors with AVX2 (checked at run time) or ARM. Not on Android.
if(NOT ANDROID)
  if(UNIX AND NOT APPLE AND NOT DEFINED VELA_WHISPER_VULKAN)
    find_package(Vulkan COMPONENTS glslc QUIET)
    find_package(SPIRV-Headers CONFIG QUIET)
    if(Vulkan_FOUND AND SPIRV-Headers_FOUND)
      set(_vela_whisper_vulkan_default ON)
    else()
      set(_vela_whisper_vulkan_default OFF)
    endif()
  else()
    set(_vela_whisper_vulkan_default OFF)
  endif()
  option(VELA_WHISPER_VULKAN "Enable Vulkan GPU acceleration for Whisper live subtitles" ${_vela_whisper_vulkan_default})
  option(VELA_WHISPER_CUDA "Enable CUDA GPU acceleration for Whisper live subtitles" OFF)
  if(UNIX AND NOT APPLE AND (VELA_WHISPER_VULKAN OR VELA_WHISPER_CUDA))
    set(_vela_whisper_dl_default ON)
  else()
    set(_vela_whisper_dl_default OFF)
  endif()
  option(VELA_WHISPER_BACKEND_DL "Build Whisper ggml backends as dynamic libraries" ${_vela_whisper_dl_default})

  include(FetchContent)
  set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
  if(VELA_WHISPER_BACKEND_DL)
    set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
    set(GGML_BACKEND_DL ON CACHE BOOL "" FORCE)
    if(UNIX AND NOT APPLE)
      set(CMAKE_BUILD_RPATH "$ORIGIN;$ORIGIN/../lib")
      set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
      set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
      set_target_properties(vlcr PROPERTIES
        BUILD_RPATH "$ORIGIN;$ORIGIN/bin;$ORIGIN/../lib"
        INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib"
        BUILD_RPATH_USE_ORIGIN ON)
    endif()
  else()
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  endif()
  set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
  set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
  if(VELA_WHISPER_VULKAN)
    set(GGML_VULKAN ON CACHE BOOL "" FORCE)
  endif()
  if(VELA_WHISPER_CUDA)
    set(GGML_CUDA ON CACHE BOOL "" FORCE)
  endif()
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|x64" OR CMAKE_OSX_ARCHITECTURES MATCHES "x86_64")
    foreach(o GGML_SSE42 GGML_AVX GGML_AVX2 GGML_BMI2 GGML_FMA GGML_F16C)
      set(${o} ON CACHE BOOL "" FORCE)
    endforeach()
  endif()
  FetchContent_Declare(whisper
    URL https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.9.5.tar.gz
    URL_HASH SHA256=ff1a9053feb509ff9d7729703355541ae9690073a6b1c40eb692c962e0dc1720
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(whisper)
  target_link_libraries(vlcr PRIVATE whisper)
  target_compile_definitions(vlcr PRIVATE VLCR_WHISPER)
  # #174: the speech detector (Silero VAD, MIT) that comes with whisper.cpp's source, for syncing subtitles
  set_source_files_properties(${whisper_SOURCE_DIR}/models/for-tests-silero-v6.2.0-ggml.bin PROPERTIES QT_RESOURCE_ALIAS silero.bin)
  qt_add_resources(vlcr "vad" PREFIX "/vad" FILES ${whisper_SOURCE_DIR}/models/for-tests-silero-v6.2.0-ggml.bin)
endif()
if(ANDROID)
  # #53: the APK (qt/packaging/android/build.sh): libVLC for Android and FFmpeg go in as extra native libraries
  set(VLCR_ANDROID_LIBS "" CACHE STRING "libvlc.so, libc++_shared.so (libVLC's) and libffmpeg.so for the APK")
  set_target_properties(vlcr PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/packaging/android
    QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
    QT_ANDROID_VERSION_CODE ${VLCR_VERSION_CODE}
    QT_ANDROID_MIN_SDK_VERSION 28
    QT_ANDROID_TARGET_SDK_VERSION 36
    QT_ANDROID_EXTRA_LIBS "${VLCR_ANDROID_LIBS}"
    QT_QML_IMPORT_PATH "${CMAKE_CURRENT_BINARY_DIR}")   # (androiddeployqt finds our VLCR module there)
elseif(WIN32)
  target_link_libraries(vlcr PRIVATE user32 crypt32 runtimeobject dbghelp dwmapi comctl32 advapi32 dxgi winmm ole32)   # (dxgi: the screen's refreshes, #140)
elseif(APPLE)
  target_link_libraries(vlcr PRIVATE "-framework IOKit" "-framework CoreFoundation")   # keeping the screen on (#61)
  # #108: the system's window buttons, Now Playing and the menu bar
  enable_language(OBJCXX)
  target_sources(vlcr PRIVATE src/mac.mm src/mac.h)
  target_link_libraries(vlcr PRIVATE "-framework AppKit" "-framework MediaPlayer")
  qt_target_qml_sources(vlcr QML_FILES qml/MacMenu.qml)
else()
  find_package(Qt6 COMPONENTS DBus)                                                     # keeping the screen on (#61)
  if(Qt6DBus_FOUND)
    target_link_libraries(vlcr PRIVATE Qt6::DBus)
    target_compile_definitions(vlcr PRIVATE VLCR_DBUS)
  endif()
endif()
set_target_properties(vlcr PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)
# the program's name: "Vela Player.exe", "Vela Player.app", "vela-player" (like v2.x)
if(WIN32)
  set_target_properties(vlcr PROPERTIES OUTPUT_NAME "Vela Player")
  target_sources(vlcr PRIVATE packaging/windows/app.rc)
elseif(APPLE)
  set_target_properties(vlcr PROPERTIES OUTPUT_NAME "Vela Player"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION} MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
else()
  set_target_properties(vlcr PROPERTIES OUTPUT_NAME "vela-player")
endif()
