cmake_minimum_required(VERSION 3.24)
project(torrent-quick VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.10 REQUIRED COMPONENTS Network Quick QuickControls2 Svg Test Widgets)
qt_standard_project_setup(REQUIRES 6.10)

file(GLOB icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg)
set_source_files_properties(qml/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# The engine: src/base of qBittorrent, as it is, without its windows and its web interface.
option(ENGINE "Build with the engine of qBittorrent; without it there are only made-up torrents" ON)
if (ENGINE)
    if (NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/engine/CMakeLists.txt)
        message(FATAL_ERROR "The engine is missing. Get it with: git submodule update --init")
    endif()
    set(GUI OFF CACHE BOOL "" FORCE)
    set(WEBUI OFF CACHE BOOL "" FORCE)
    set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL ON) # what the engine finds is needed here for linking
    add_subdirectory(engine EXCLUDE_FROM_ALL)
    if (MINGW)
        # Qt for MinGW sets another NTDDI_VERSION, and two values are an error.
        get_target_property(definitions qbt_common_cfg INTERFACE_COMPILE_DEFINITIONS)
        list(FILTER definitions EXCLUDE REGEX "^NTDDI_VERSION=")
        set_target_properties(qbt_common_cfg PROPERTIES INTERFACE_COMPILE_DEFINITIONS "${definitions}")
    endif()
endif()

# Everything except main(), so that the tests use the very same window.
qt_add_library(window STATIC)
qt_add_qml_module(window
    URI TorrentQuick
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/TorrentQuick
    SOURCES
        src/torrent.h
        src/torrentmodel.h src/torrentmodel.cpp
        src/rowselection.h src/rowselection.cpp
        src/filemodel.h src/filemodel.cpp
        src/memory.h src/memory.cpp
        src/engine.h src/engine.cpp
        src/demo.h src/demo.cpp
    QML_FILES
        qml/Look.qml qml/Main.qml qml/Glyph.qml qml/ToolAction.qml qml/SearchBox.qml
        qml/Filters.qml qml/TorrentTable.qml qml/Details.qml qml/Bar.qml qml/LookMenu.qml qml/LookMenuItem.qml
        qml/LookDialog.qml qml/LookButton.qml qml/LookCheck.qml
        qml/LookField.qml qml/Tick.qml qml/Files.qml qml/Settings.qml qml/SettingsLine.qml
        qml/TorrentMenu.qml qml/NameDialog.qml qml/LookSeparator.qml
    RESOURCES ${icons}
)
target_include_directories(window PUBLIC src)
target_link_libraries(window PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Svg)
target_compile_options(window PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>)

if (ENGINE)
    qt_add_library(qbtengine STATIC src/qbtengine.h src/qbtengine.cpp)
    target_include_directories(qbtengine PRIVATE engine/src)
    target_link_libraries(qbtengine PUBLIC window PRIVATE qbt_base)
endif()

qt_add_executable(torrent-quick src/main.cpp src/backdrop.h src/backdrop.cpp src/handover.h src/handover.cpp src/tray.h src/tray.cpp)
qt_add_resources(torrent-quick app PREFIX / FILES app/torrent-quick.svg)
if (WIN32)
    enable_language(RC)
    target_sources(torrent-quick PRIVATE app/torrent-quick.rc)
    target_link_libraries(torrent-quick PRIVATE dwmapi)
endif()
set_target_properties(torrent-quick PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE TRUE)
target_link_libraries(torrent-quick PRIVATE window windowplugin Qt6::Network Qt6::Svg Qt6::Widgets)
if (ENGINE)
    target_compile_definitions(torrent-quick PRIVATE WITH_ENGINE)
    target_link_libraries(torrent-quick PRIVATE qbtengine)
endif()

enable_testing()
qt_add_executable(tst_window test/tst_window.cpp src/handover.h src/handover.cpp)
target_link_libraries(tst_window PRIVATE window windowplugin Qt6::Network Qt6::Test)
if (ENGINE)
    if (NOT TARGET LibtorrentRasterbar::torrent-rasterbar)
        find_package(LibtorrentRasterbar REQUIRED) # for the other side of the download
    endif()
    qt_add_executable(tst_engine test/tst_engine.cpp)
    target_include_directories(tst_engine PRIVATE engine/src)
    target_link_libraries(tst_engine PRIVATE qbt_base qbtengine Qt6::Test LibtorrentRasterbar::torrent-rasterbar)
    add_test(NAME engine COMMAND tst_engine)
    set_tests_properties(engine PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()
add_test(NAME window COMMAND tst_window)
set_tests_properties(window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
