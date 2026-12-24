cmake_minimum_required(VERSION 3.24)
project(torrent-quick VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.10 REQUIRED COMPONENTS Network Quick QuickControls2 Svg Test Widgets)
qt_standard_project_setup(REQUIRES 6.10)

file(GLOB icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg)
set_source_files_properties(qml/Look.qml qml/Rate.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# The engine: src/base of qBittorrent, as it is, without its windows.
option(ENGINE "Build with the engine of qBittorrent; without it there are only made-up torrents" ON)
if (ENGINE)
    if (NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/engine/CMakeLists.txt)
        message(FATAL_ERROR "The engine is missing. Get it with: git submodule update --init")
    endif()
    set(GUI OFF CACHE BOOL "" FORCE)
    set(WEBUI ON CACHE BOOL "" FORCE)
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
        src/hands.h src/rows.h src/rowselection.h src/rowselection.cpp
        src/filemodel.h src/filemodel.cpp
        src/speed.h src/speed.cpp
        src/piecebar.h src/piecebar.cpp
        src/paths.h src/setting.h
        src/desktop.h src/desktop.cpp src/languages.h src/languages.cpp
        src/memory.h src/memory.cpp
        src/feeds.h src/finder.h
        src/torrentlist.h src/torrentlist.cpp src/adding.h src/adding.cpp src/engine.h src/engine.cpp
        src/demolist.h src/demolist.cpp src/demoadding.h src/demoadding.cpp src/demo.h src/demo.cpp src/demoparts.h src/demoparts.cpp
    QML_FILES
        qml/Look.qml qml/Rate.qml qml/Main.qml qml/Glyph.qml qml/ToolAction.qml qml/SearchBox.qml
        qml/Filters.qml qml/TorrentTable.qml qml/Details.qml qml/Bar.qml qml/LookMenu.qml qml/LookMenuItem.qml
        qml/LookDialog.qml qml/LookButton.qml qml/LookCheck.qml
        qml/LookField.qml qml/Tick.qml qml/Files.qml qml/Settings.qml qml/SettingRow.qml qml/SettingsLine.qml
        qml/TorrentMenu.qml qml/NameDialog.qml qml/LookSeparator.qml
        qml/InfoTable.qml qml/Lines.qml qml/LookArea.qml qml/Speed.qml qml/About.qml
        qml/LookChoice.qml qml/Heading.qml qml/ChoiceLine.qml qml/FolderLine.qml qml/ShareLimits.qml qml/AddOptions.qml
        qml/AddWindow.qml qml/LimitsWindow.qml qml/CategoryDialog.qml qml/MakeWindow.qml qml/WatchWindow.qml
        qml/NameLine.qml qml/LookTab.qml qml/KeysWindow.qml qml/LookHandle.qml qml/FeedsView.qml qml/RulesWindow.qml qml/FindView.qml
        qml/Journal.qml qml/Statistics.qml qml/Lock.qml qml/Finishing.qml qml/Program.qml qml/TakeOverWindow.qml
    RESOURCES ${icons}
)
target_include_directories(window PUBLIC src)

# Every i18n/torrent-quick_*.ts is a language of the window; the engine brings its own words for it.
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
file(GLOB languages CONFIGURE_DEPENDS i18n/torrent-quick_*.ts)
set(all_languages ${languages})
if (ENGINE)
    foreach (one ${languages})
        string(REGEX REPLACE ".*torrent-quick_(.*)$" "engine/src/lang/qbittorrent_\\1" theirs ${one})
        if (EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${theirs})
            list(APPEND all_languages ${theirs})
        endif()
    endforeach()
endif()
set_source_files_properties(${all_languages} PROPERTIES OUTPUT_LOCATION ${CMAKE_CURRENT_BINARY_DIR}/i18n)
qt_add_lrelease(TS_FILES ${all_languages} QM_FILES_OUTPUT_VARIABLE translations OPTIONS -silent)
qt_add_resources(window translations PREFIX /i18n BASE ${CMAKE_CURRENT_BINARY_DIR}/i18n FILES ${translations})
target_link_libraries(window PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Svg)
if (WIN32)
    target_link_libraries(window PRIVATE shell32)
endif()
target_compile_options(window PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>)

if (ENGINE)
    qt_add_library(qbtengine STATIC src/qbtengine.h src/qbtengine.cpp src/qbtlist.h src/qbtlist.cpp src/qbtadding.h src/qbtadding.cpp src/qbtmore.cpp src/takeover.h src/takeover.cpp src/adder.h src/maker.h src/maker.cpp src/threads.h src/threads.cpp
        src/qbtsettings.cpp src/options.h src/options.cpp src/qbtfeeds.h src/qbtfeeds.cpp src/qbtfinder.h src/qbtfinder.cpp engine/src/searchengine/searchengine.qrc src/host.h src/host.cpp
        engine/src/app/filelogger.h engine/src/app/filelogger.cpp engine/src/gui/powermanagement/inhibitor.h engine/src/gui/powermanagement/inhibitor.cpp)
    if (WIN32)
        target_sources(qbtengine PRIVATE engine/src/gui/powermanagement/inhibitorwindows.h engine/src/gui/powermanagement/inhibitorwindows.cpp)
    elseif (APPLE)
        target_sources(qbtengine PRIVATE engine/src/gui/powermanagement/inhibitormacos.h engine/src/gui/powermanagement/inhibitormacos.cpp)
        target_link_libraries(qbtengine PRIVATE "-framework IOKit" "-framework CoreFoundation")
    else()
        find_package(Qt6 REQUIRED COMPONENTS DBus)
        target_sources(qbtengine PRIVATE engine/src/gui/powermanagement/inhibitordbus.h engine/src/gui/powermanagement/inhibitordbus.cpp)
        target_compile_definitions(qbtengine PRIVATE QBT_USES_DBUS)
        target_link_libraries(qbtengine PRIVATE Qt6::DBus)
    endif()
    file(GLOB web_languages CONFIGURE_DEPENDS engine/src/webui/www/translations/webui_*.ts)
    set_source_files_properties(${web_languages} PROPERTIES OUTPUT_LOCATION ${CMAKE_CURRENT_BINARY_DIR}/web)
    qt_add_lrelease(TS_FILES ${web_languages} QM_FILES_OUTPUT_VARIABLE web_translations OPTIONS -silent)
    qt_add_resources(qbtengine web_translations PREFIX /www/translations BASE ${CMAKE_CURRENT_BINARY_DIR}/web FILES ${web_translations})
    set_target_properties(qbtengine PROPERTIES AUTORCC ON) # the plugins of the search
    target_include_directories(qbtengine PRIVATE engine/src)
    target_link_libraries(qbtengine PUBLIC window PRIVATE qbt_base qbt_webui)
endif()

qt_add_executable(torrent-quick src/main.cpp src/backdrop.h src/backdrop.cpp src/handover.h src/handover.cpp src/tray.h src/tray.cpp)
target_compile_definitions(torrent-quick PRIVATE TORRENT_QUICK_VERSION="${PROJECT_VERSION}")
qt_add_resources(torrent-quick app PREFIX / FILES app/torrent-quick.svg)
if (WIN32)
    enable_language(RC)
    target_sources(torrent-quick PRIVATE app/torrent-quick.rc)
    target_link_libraries(torrent-quick PRIVATE dwmapi)
endif()
set_target_properties(torrent-quick PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/app/Info.plist.in MACOSX_BUNDLE_GUI_IDENTIFIER io.github.torrent-quick
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION} MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
if (UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS torrent-quick RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES app/torrent-quick.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES app/torrent-quick.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()
target_link_libraries(torrent-quick PRIVATE window windowplugin Qt6::Network Qt6::Svg Qt6::Widgets)
if (ENGINE)
    target_compile_definitions(torrent-quick PRIVATE WITH_ENGINE)
    target_link_libraries(torrent-quick PRIVATE qbtengine)
endif()

enable_testing()
qt_add_executable(tst_window test/tst_window.cpp src/handover.h src/handover.cpp)
target_compile_definitions(tst_window PRIVATE SOURCE_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tst_window PRIVATE window windowplugin Qt6::Network Qt6::Test)
if (ENGINE)
    if (NOT TARGET LibtorrentRasterbar::torrent-rasterbar)
        find_package(LibtorrentRasterbar REQUIRED) # for the other side of the download
    endif()
    qt_add_executable(tst_engine test/tst_engine.cpp)
    target_include_directories(tst_engine PRIVATE engine/src)
    target_link_libraries(tst_engine PRIVATE qbt_base qbtengine Qt6::Test LibtorrentRasterbar::torrent-rasterbar)
    add_test(NAME engine COMMAND tst_engine)
    set_tests_properties(engine PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1" TIMEOUT 600)
endif()
add_test(NAME window COMMAND tst_window)
set_tests_properties(window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_FORCE_STDERR_LOGGING=1")
