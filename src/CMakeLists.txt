set(EMERALD_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
option(EMERALD_ANDROID "Build the launcher as an Android shared library" OFF)
file(MAKE_DIRECTORY "${EMERALD_GENERATED_DIR}")
add_subdirectory(Formats)
set(EMERALD_EMBED_OUTPUT "${EMERALD_GENERATED_DIR}/EmbeddedAssets.cpp")
if(EMERALD_PREGENERATED_EMBED)
    set(EMERALD_EMBED_OUTPUT "${EMERALD_PREGENERATED_EMBED}")
else()
    add_executable(emerald_embed "${CMAKE_SOURCE_DIR}/tools/EmbedAssets.cpp")
    set_target_properties(emerald_embed PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools"
    )

    file(GLOB_RECURSE EMERALD_ASSET_FILES CONFIGURE_DEPENDS
        "${EMERALD_PUBLIC_DIR}/*"
        "${EMERALD_RESOURCE_DIR}/*"
        "${EMERALD_UI_DOCS_DIR}/*"
    )

    add_custom_command(
        OUTPUT "${EMERALD_EMBED_OUTPUT}"
        COMMAND emerald_embed "${EMERALD_EMBED_OUTPUT}"
                public "${EMERALD_PUBLIC_DIR}"
                resources "${EMERALD_RESOURCE_DIR}"
                UiDocs "${EMERALD_UI_DOCS_DIR}"
        DEPENDS emerald_embed ${EMERALD_ASSET_FILES}
        COMMENT "Embedding public/, resources/ and UiDocs/ into the executable"
        VERBATIM
    )
endif()

set(EMERALD_CORE_SOURCES
    Core/EmbeddedAssets.cpp
    ${EMERALD_EMBED_OUTPUT}
    Core/Fs.cpp
    Core/Log.cpp
    Core/Paths.cpp
    bad1/bad1.cpp
    bad1/BadApplePlayer.cpp
    Config/ConfigSchema.cpp
    Config/ConfigStore.cpp
    Platform/Platform.cpp
    Platform/AndroidBridge.cpp
    Platform/Process.cpp
    Launch/Servers.cpp
    Launch/GoldMapper.cpp
    Launch/LaunchPlan.cpp
    Launch/GameLauncher.cpp
    Launch/MacosRuntime.cpp
    Launch/LaunchService.cpp
    Instances/InstanceManager.cpp
    Instances/ArgsSchema.cpp
    Instances/Downloader.cpp
    Instances/Installer.cpp
    Instances/Dlc.cpp
    Instances/Backup.cpp
    Instances/Editions.cpp
    Instances/DownloadManager.cpp
    Instances/InstanceSync.cpp
    Instances/RunnerDownloader.cpp
    Instances/Runners.cpp
    Instances/Workshop.cpp
    Instances/WorkshopStore.cpp
    Instances/UpdateChecker.cpp
    Converter/Converter.cpp
    Converter/JavaConverter.cpp
    Converter/X360Converter.cpp
    Converter/Ps3Converter.cpp
    Converter/Java/Nbt.cpp
    Converter/Java/Region.cpp
    Converter/Java/LevelDat.cpp
    Converter/Java/Chunk.cpp
    Converter/Java/BlockMapping.cpp
    Net/HttpClient.cpp
    Net/LceOnline.cpp
    Net/LceRelay.cpp
    Playtime/PlaytimeStore.cpp
    State/StateStore.cpp
    Migration/Migration.cpp
    Integrations/SteamShortcuts.cpp
)

if(WIN32)
    set(LEVELDB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LEVELDB_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(LEVELDB_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_SOURCE_DIR}/third_party/leveldb" "${CMAKE_BINARY_DIR}/third_party/leveldb" EXCLUDE_FROM_ALL)
    list(APPEND EMERALD_CORE_SOURCES Migration/LeveldbStorage.cpp)
else()
    list(APPEND EMERALD_CORE_SOURCES Migration/WebkitStorage.cpp)
endif()
add_library(emerald_core STATIC ${EMERALD_CORE_SOURCES})
if(NOT MSVC)
    set_source_files_properties("${EMERALD_EMBED_OUTPUT}" PROPERTIES COMPILE_OPTIONS "-g0")
endif()
target_include_directories(emerald_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(emerald_core
    PUBLIC
        SDL3::SDL3
        nlohmann_json::nlohmann_json
        lazuli
)

if(WIN32)
    target_link_libraries(emerald_core PRIVATE leveldb)
else()
    target_link_libraries(emerald_core PRIVATE SQLite::SQLite3)
endif()
find_package(ZLIB REQUIRED)
target_link_libraries(emerald_core
    PRIVATE
        CURL::libcurl
        PkgConfig::EMERALD_ARCHIVE
        ZLIB::ZLIB
        je2be
        emerald_stb
        emerald_webp
)
if(WIN32)
    target_link_libraries(emerald_core PUBLIC ws2_32)
endif()

emerald_apply_warnings(emerald_core)
find_package(Threads REQUIRED)
add_library(emerald_miniaudio STATIC Audio/MiniaudioImpl.cpp)
target_include_directories(emerald_miniaudio SYSTEM PUBLIC "${EMERALD_MINIAUDIO_INCLUDE_DIR}")
if(EXISTS "${EMERALD_MINIAUDIO_INCLUDE_DIR}/extras/stb_vorbis.c")
    target_compile_definitions(emerald_miniaudio PRIVATE EMERALD_MINIAUDIO_VORBIS)
endif()
if(WIN32)
    target_link_libraries(emerald_miniaudio PUBLIC winmm ole32 user32)
elseif(APPLE)
    target_link_libraries(emerald_miniaudio PUBLIC
        Threads::Threads
        "-framework CoreFoundation"
        "-framework CoreAudio"
        "-framework AudioToolbox"
    )
elseif(ANDROID)
    target_link_libraries(emerald_miniaudio PUBLIC
        Threads::Threads
        OpenSLES
        aaudio
        ${CMAKE_DL_LIBS}
        m
    )
else()
    target_link_libraries(emerald_miniaudio PUBLIC
        Threads::Threads
        ${CMAKE_DL_LIBS}
        m
    )
endif()

add_library(emerald_audio STATIC
    Audio/AudioEngine.cpp
)

target_link_libraries(emerald_audio
    PUBLIC
        emerald_core
    PRIVATE
        emerald_miniaudio
)

emerald_apply_warnings(emerald_audio)
set(EMERALD_UI_SOURCES #neo: yes im listing them manually. i need a specific order. you cannot convince me to use glob.
    Ui/Markdown.cpp
    Ui/EditionResolver.cpp
    Ui/AppViews.cpp
    Ui/Views/HomeView.cpp
    Ui/Views/LceOnlineView.cpp
    Ui/Views/SettingsView.cpp
    Ui/Views/SetupView.cpp
    Ui/Views/OverlayView.cpp
    Ui/Views/VersionsView.cpp
    Ui/Views/CreditsView.cpp
    Ui/Views/SkinsView.cpp
    Ui/Views/SkinEditorView.cpp
    Ui/Views/ScreenshotsView.cpp
    Ui/Views/GoldMapperView.cpp
    Ui/Views/WorkshopView.cpp
    Ui/Views/DevToolsView.cpp
    Ui/Views/PckEditorView.cpp
    Ui/Views/ColEditorView.cpp
    Ui/Views/ArcEditorView.cpp
    Ui/Views/GrfEditorView.cpp
    Ui/Views/LocEditorView.cpp
    Ui/Views/OptionsEditorView.cpp
    Skins/SkinLibrary.cpp
    Skins/SkinAssets.cpp
    Skins/SkinFetch.cpp
    Skins/SkinSync.cpp
    Skins/SkinModel3D.cpp
    Skins/SkinUiState.cpp
    Skins/SkinElements.cpp
    Ui/ClickVfx.cpp
)

add_library(emerald_ui STATIC ${EMERALD_UI_SOURCES})
target_link_libraries(emerald_ui
    PUBLIC
        emerald_core
        emerald_audio
        emerald_formats
        lazuli
    PRIVATE
        SDL3::SDL3
        SDL3_ttf::SDL3_ttf
        pugixml::pugixml
        emerald_stb
)

emerald_apply_warnings(emerald_ui)
set(EMERALD_APP_SOURCES
    Main.cpp
    App/Application.cpp
    EDB/EdbServer.cpp
    EDB/Commands.cpp
)
if(WIN32)
    list(APPEND EMERALD_APP_SOURCES "${CMAKE_SOURCE_DIR}/resources/appicon.rc")
endif()
if(EMERALD_ANDROID)
    add_library(emerald SHARED ${EMERALD_APP_SOURCES})
    set_target_properties(emerald PROPERTIES
        OUTPUT_NAME "main"
    )
    target_compile_definitions(emerald PRIVATE EMERALD_ANDROID)
else()
    add_executable(emerald
        WIN32
        MACOSX_BUNDLE
        ${EMERALD_APP_SOURCES}
    )

    set_target_properties(emerald PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Emerald Legacy Launcher"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.emerald.legacy"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_STRING "Emerald Legacy Launcher ${PROJECT_VERSION}"
        OUTPUT_NAME "emerald-legacy-launcher"
    )
    if(APPLE)
        set_target_properties(emerald PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/pkg/macos/Info.plist.in")
    endif()
endif()

target_link_libraries(emerald
    PRIVATE
        emerald_ui
        emerald_integrations
        discord_ipc_cpp
        pugixml::pugixml
)

emerald_apply_warnings(emerald)
set(EMERALD_INTEGRATIONS_SOURCES
    Integrations/DiscordRpc.cpp
)
add_library(emerald_integrations STATIC ${EMERALD_INTEGRATIONS_SOURCES})
target_link_libraries(emerald_integrations
    PUBLIC
        emerald_core
    PRIVATE
        CURL::libcurl
)

emerald_apply_warnings(emerald_integrations)
add_subdirectory(discord_ipc_cpp)
target_include_directories(emerald_integrations PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/discord_ipc_cpp/include")
