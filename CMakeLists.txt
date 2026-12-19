cmake_minimum_required(VERSION 3.22)

project(SonaMusic VERSION 0.2.12 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Qml
    Quick
    QuickControls2
    Network
    Multimedia
    Svg
    Concurrent
    ShaderTools
)

qt_standard_project_setup(REQUIRES 6.5)

set(CORE_SOURCES
    src/core/AsyncGate.h
    src/core/MediaRuntime.h
    src/core/SettingsStore.h
    src/core/SettingsStore.cpp
    src/core/Models.h
    src/core/Models.cpp
    src/core/SubsonicClient.h
    src/core/SubsonicClient.cpp
    src/core/CoverImageProvider.h
    src/core/CoverImageProvider.cpp
    src/core/IconImageProvider.h
    src/core/IconImageProvider.cpp
    src/core/CoverColorExtractor.h
    src/core/CoverColorExtractor.cpp
    src/core/LyricsController.h
    src/core/LyricsController.cpp
    src/core/LibraryController.h
    src/core/LibraryController.cpp
    src/core/PlayerController.h
    src/core/PlayerController.cpp
    src/core/TrayController.h
    src/core/TrayController.cpp
)

set(CPP_SOURCES
    src/main.cpp
    ${CORE_SOURCES}
)

set(QML_FILES
    qml/Theme.qml
    qml/Main.qml
    qml/components/Icon.qml
    qml/components/IconButton.qml
    qml/components/RoundedImage.qml
    qml/components/AppleLyricsView.qml
    qml/components/AppTextField.qml
    qml/components/BounceHighlight.qml
    qml/components/FastWheelScroll.qml
    qml/components/SegmentedTabs.qml
    qml/components/Sidebar.qml
    qml/components/TopBar.qml
    qml/components/WindowControls.qml
    qml/components/WindowDragArea.qml
    qml/components/PlayerDock.qml
    qml/components/AlbumCard.qml
    qml/components/TrackRow.qml
    qml/views/LoginView.qml
    qml/views/HomeView.qml
    qml/views/RecordShelfView.qml
    qml/views/CoverflowView.qml
    qml/views/GenresView.qml
    qml/views/DetailView.qml
    qml/views/SearchView.qml
    qml/views/NowPlayingView.qml
    qml/views/SettingsView.qml
)

set(SVG_ICONS
    assets/icons/check.svg
    assets/icons/chevron-down.svg
    assets/icons/chevron-left.svg
    assets/icons/chevron-right.svg
    assets/icons/columns.svg
    assets/icons/disc.svg
    assets/icons/grid.svg
    assets/icons/heart-filled.svg
    assets/icons/heart.svg
    assets/icons/home.svg
    assets/icons/layers.svg
    assets/icons/list-music.svg
    assets/icons/log-out.svg
    assets/icons/mic.svg
    assets/icons/music.svg
    assets/icons/pause.svg
    assets/icons/play.svg
    assets/icons/radio.svg
    assets/icons/repeat-1.svg
    assets/icons/repeat.svg
    assets/icons/search.svg
    assets/icons/server.svg
    assets/icons/settings.svg
    assets/icons/shuffle.svg
    assets/icons/skip-back.svg
    assets/icons/skip-forward.svg
    assets/icons/sliders.svg
    assets/icons/sparkles.svg
    assets/icons/tags.svg
    assets/icons/volume-2.svg
    assets/icons/volume-x.svg
    assets/icons/x.svg
)

set_source_files_properties(qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_executable(sona-music
    ${CPP_SOURCES}
)

target_include_directories(sona-music PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(sona-music PRIVATE
    SONA_APP_VERSION="${PROJECT_VERSION}"
)

qt_add_qml_module(sona-music
    URI YesPlayMusic
    VERSION 1.0
    QML_FILES ${QML_FILES}
    RESOURCES
        ${SVG_ICONS}
        assets/app/sona-music.svg
)

qt_add_shaders(sona-music "yesplaymusic_shaders"
    PREFIX "/qt/qml/YesPlayMusic"
    FILES
        shaders/rounded_image.frag
        shaders/ambient_mesh.frag
        shaders/lyrics_viewport.frag
        shaders/breathing_dots.frag
)

target_link_libraries(sona-music PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::Multimedia
    Qt6::Svg
    Qt6::Concurrent
)

install(TARGETS sona-music
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(sona-core-tests
        tests/test_core.h
        tests/test_core.cpp
        src/core/AsyncGate.h
        src/core/SettingsStore.h
        src/core/SettingsStore.cpp
        src/core/Models.h
        src/core/Models.cpp
        src/core/SubsonicClient.h
        src/core/SubsonicClient.cpp
        src/core/CoverImageProvider.h
        src/core/CoverImageProvider.cpp
        src/core/CoverColorExtractor.h
        src/core/CoverColorExtractor.cpp
        src/core/LyricsController.h
        src/core/LyricsController.cpp
        src/core/LibraryController.h
        src/core/LibraryController.cpp
        src/core/PlayerController.h
        src/core/PlayerController.cpp
    )
    target_include_directories(sona-core-tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_compile_definitions(sona-core-tests PRIVATE
        SONA_APP_VERSION="${PROJECT_VERSION}"
    )
    target_link_libraries(sona-core-tests PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::Network
        Qt6::Multimedia
        Qt6::Concurrent
        Qt6::Test
    )
    add_test(NAME sona-core-tests COMMAND sona-core-tests)
endif()
