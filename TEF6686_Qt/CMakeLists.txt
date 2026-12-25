cmake_minimum_required(VERSION 3.21)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION)
string(STRIP "${APP_VERSION}" APP_VERSION)
project(TEF6686Display VERSION "${APP_VERSION}" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(CTest)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network SerialPort)
qt_standard_project_setup()

add_library(tuner STATIC
    src/Tuner.cpp src/Tuner.h
    src/Language.cpp src/Language.h
    src/Link.cpp src/Link.h
    src/Display.cpp src/Display.h
    src/Screen.cpp src/Screen.h)
target_include_directories(tuner PUBLIC src)
target_link_libraries(tuner PUBLIC Qt6::Widgets Qt6::Network Qt6::SerialPort)

qt_add_executable(TEF6686Display WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/MainWindow.cpp src/MainWindow.h
    src/ScanPlot.cpp src/ScanPlot.h
    src/MpxPlot.cpp src/MpxPlot.h
    src/Panel.cpp src/Panel.h)
target_link_libraries(TEF6686Display PRIVATE tuner)
if(WIN32)
    enable_language(RC)
    target_sources(TEF6686Display PRIVATE resources/icon/icon.rc)
elseif(APPLE)
    target_sources(TEF6686Display PRIVATE resources/icon/icon.icns)
    set_source_files_properties(resources/icon/icon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(TEF6686Display PROPERTIES MACOSX_BUNDLE_ICON_FILE icon.icns)
endif()
target_compile_definitions(TEF6686Display PRIVATE APP_VERSION="${APP_VERSION}")
qt_add_resources(TEF6686Display assets PREFIX / BASE resources FILES resources/display-assets.json resources/en.json)
set_target_properties(TEF6686Display PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "TEF6686 Display"
    MACOSX_BUNDLE_GUI_IDENTIFIER "nl.tef6686.display"
    MACOSX_BUNDLE_BUNDLE_VERSION "${APP_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${APP_VERSION}")

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(tuner_test tests/tuner_test.cpp)
    qt_add_resources(tuner_test test_assets PREFIX / BASE resources FILES resources/display-assets.json resources/en.json)
    target_link_libraries(tuner_test PRIVATE tuner Qt6::Test)
    target_compile_definitions(tuner_test PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/src")
    add_test(NAME tuner_test COMMAND tuner_test)
    qt_add_executable(window_test tests/window_test.cpp
        src/MainWindow.cpp src/MainWindow.h
        src/ScanPlot.cpp src/ScanPlot.h
        src/MpxPlot.cpp src/MpxPlot.h
        src/Panel.cpp src/Panel.h)
    qt_add_resources(window_test window_assets PREFIX / BASE resources FILES resources/display-assets.json resources/en.json)
    target_link_libraries(window_test PRIVATE tuner Qt6::Test)
    add_test(NAME window_test COMMAND window_test)
endif()
