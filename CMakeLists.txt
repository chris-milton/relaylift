# Relay Lift, a Windows app built with Qt 6 (relaylift.exe), and the same
# machines in a terminal (relaylift-tui.exe), both running the one relay
# simulation in core/. bin\build.ps1 and bin\test.ps1 build against MSYS2's
# shared Qt; bin\package.ps1 against its static Qt, for exes that need nothing
# beside them.
cmake_minimum_required(VERSION 3.25)
project(relaylift VERSION 0.2.0 DESCRIPTION "A relay-logic elevator and its mechanical floor selector" LANGUAGES CXX)
set(APP_DISPLAY_NAME "Relay Lift")
set(TUI_DISPLAY_NAME "Relay Lift (terminal)")
if(NOT WIN32)
  message(FATAL_ERROR "${APP_DISPLAY_NAME} builds for Windows only.")
endif()
enable_language(RC)

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick QuickControls2 Multimedia)
set(qt_modules Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
qt_standard_project_setup(REQUIRES 6.8)
option(BUILD_TESTING "Build the tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(APP_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/relaylift.ico)
configure_file(cmake/appinfo.h.in appinfo.h @ONLY)
# Each exe's icon, name and version, from the one template.
function(configure_app_rc out display file)
  set(APP_DISPLAY_NAME "${display}")
  set(APP_FILE_NAME "${file}")
  configure_file(cmake/app.rc.in ${out} @ONLY)
endfunction()
configure_app_rc(app.rc "${APP_DISPLAY_NAME}" "${APP_DISPLAY_NAME}.exe")
configure_app_rc(tui.rc "${TUI_DISPLAY_NAME}" "relaylift-tui.exe")

function(app_warnings target)
  if(MSVC)
    target_compile_options(${target} PUBLIC /W4 /utf-8 /permissive-)
  else()
    target_compile_options(${target} PUBLIC -Wall -Wextra)
  endif()
endfunction()

# The machines themselves, relay by relay, in plain C++ with no Qt: the
# window and the terminal version both run them.
add_library(relaycore STATIC core/elevator.cpp core/elevator.h core/descriptions.cpp core/descriptions.h)
target_include_directories(relaycore PUBLIC core)
app_warnings(relaycore)

# All of src/ but main.cpp, compiled once for the exe and the tests: the C++,
# and the QML as the module "relaylift", compiled ahead of time so the window isn't
# parsed from source at startup. The exe and the tests link all of it (a whole
# archive): nothing calls the QML type registrations, so a linker would drop
# them otherwise.
file(GLOB lib_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM lib_sources ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
file(GLOB lib_qml CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} src/*.qml)
foreach(file IN LISTS lib_qml)
  cmake_path(GET file FILENAME alias)
  set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${alias})
endforeach()
qt_add_library(relayliftlib STATIC ${lib_sources})
qt_add_qml_module(relayliftlib URI relaylift VERSION 1.0 NO_PLUGIN QML_FILES ${lib_qml})
target_include_directories(relayliftlib PUBLIC src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(relayliftlib PUBLIC relaycore ${qt_modules})
app_warnings(relayliftlib)

# A windowed app, with no console behind it, carrying its icon and version.
qt_add_executable(relaylift WIN32 src/main.cpp ${CMAKE_CURRENT_BINARY_DIR}/app.rc)
# It names the Qt modules itself as well: for a static build Qt finds the
# plugins to link in from the exe's own dependencies, and can't see through
# the whole-archive wrapper to the library's.
target_link_libraries(relaylift PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,relayliftlib>" ${qt_modules})

# Against a static Qt, the exe carries everything of Qt it uses (the QML
# modules the window imports and their plugins) and MinGW's runtime, leaving
# only DLLs that come with Windows.
get_target_property(qt_core_type Qt6::Core TYPE)
if(qt_core_type STREQUAL "STATIC_LIBRARY")
  qt_import_qml_plugins(relaylift PATH_TO_SCAN ${CMAKE_CURRENT_SOURCE_DIR}/src)
  # Nothing is read from image files or fetched: no image format, icon
  # engine, TLS or network status plugins.
  qt_import_plugins(relaylift EXCLUDE_BY_TYPE imageformats iconengines tls networkinformation)
  if(MINGW)
    include(cmake/StaticWindows.cmake)
    static_windows_executable(relaylift)
  endif()
endif()

# The terminal version draws with FTXUI (MIT license), built from its source
# here, fetched once per build folder and checked against its hash, so it
# links into the exe like the rest.
include(FetchContent)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(FTXUI_QUIET ON CACHE BOOL "" FORCE)
FetchContent_Declare(ftxui
  URL https://github.com/ArthurSonzogni/FTXUI/archive/refs/tags/v7.0.3.tar.gz
  URL_HASH SHA256=e7c62ffe19009759821b4f0f8df7f2a6fb83784c3a9f1477d81f56d3ee723c88
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  EXCLUDE_FROM_ALL)
# Qt's moc has nothing to do in it.
set(CMAKE_AUTOMOC OFF)
FetchContent_MakeAvailable(ftxui)
set(CMAKE_AUTOMOC ON)

# Everything of the terminal version but its main.cpp, for the exe and its
# tests: the controls (the window's Backend, without Qt) and the screen.
add_library(relaytui STATIC tui/machine.cpp tui/machine.h tui/view.cpp tui/view.h)
target_include_directories(relaytui PUBLIC tui ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(relaytui PUBLIC relaycore ftxui::component ftxui::dom ftxui::screen)
app_warnings(relaytui)

# A console program, with MinGW's C++ runtime linked in, so it too is one exe
# that needs only what Windows has.
add_executable(relaylift-tui tui/main.cpp ${CMAKE_CURRENT_BINARY_DIR}/tui.rc)
target_link_libraries(relaylift-tui PRIVATE relaytui)
if(MINGW)
  target_link_options(relaylift-tui PRIVATE -static)
endif()
# None of the Qt-free code has anything for Qt's moc.
set_target_properties(relaycore relaytui relaylift-tui PROPERTIES AUTOMOC OFF)

# The tests drive the simulation directly, the real window offscreen, and the
# terminal version's controls and screen as text.
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  enable_testing()
  qt_add_executable(relaylift_tests tests/relaylift_tests.cpp tests/harness.h)
  target_link_libraries(relaylift_tests PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,relayliftlib>" Qt6::Test)
  add_test(NAME relaylift_tests COMMAND relaylift_tests)
  set_tests_properties(relaylift_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

  qt_add_executable(relaylift_tui_tests tests/relaylift_tui_tests.cpp)
  target_link_libraries(relaylift_tui_tests PRIVATE relaytui Qt6::Test)
  add_test(NAME relaylift_tui_tests COMMAND relaylift_tui_tests)
endif()
