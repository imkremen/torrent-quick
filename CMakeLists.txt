cmake_minimum_required(VERSION 3.21)
project(torrent-quick VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.10 REQUIRED COMPONENTS Quick QuickControls2 Svg Test)
qt_standard_project_setup(REQUIRES 6.10)

file(GLOB icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg)
set_source_files_properties(qml/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Everything except main(), so that the tests use the very same window.
qt_add_library(window STATIC)
qt_add_qml_module(window
    URI TorrentQuick
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/TorrentQuick
    SOURCES
        src/torrent.h
        src/torrentmodel.h src/torrentmodel.cpp
        src/rowselection.h src/rowselection.cpp
        src/demo.h src/demo.cpp
    QML_FILES
        qml/Look.qml qml/Main.qml qml/Glyph.qml qml/ToolAction.qml qml/SearchBox.qml
        qml/Filters.qml qml/TorrentTable.qml qml/Details.qml qml/Bar.qml qml/LookMenu.qml qml/LookMenuItem.qml
    RESOURCES ${icons}
)
target_include_directories(window PUBLIC src)
target_link_libraries(window PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Svg)
target_compile_options(window PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>)

qt_add_executable(torrent-quick src/main.cpp)
set_target_properties(torrent-quick PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE TRUE)
target_link_libraries(torrent-quick PRIVATE window windowplugin)

enable_testing()
qt_add_executable(tst_window test/tst_window.cpp)
target_link_libraries(tst_window PRIVATE window windowplugin Qt6::Test)
add_test(NAME window COMMAND tst_window)
set_tests_properties(window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
