# Relay Lift (relaylift.exe), a Windows app built with Qt 6. bin\build.ps1 and
# bin\test.ps1 build against MSYS2's shared Qt; bin\package.ps1 against its
# static Qt, for one exe that needs nothing beside it.
cmake_minimum_required(VERSION 3.25)
project(relaylift VERSION 0.2.0 DESCRIPTION "A relay-logic elevator and its mechanical floor selector" LANGUAGES CXX)
set(APP_DISPLAY_NAME "Relay Lift")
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
configure_file(cmake/app.rc.in app.rc @ONLY)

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
target_link_libraries(relayliftlib PUBLIC ${qt_modules})
if(MSVC)
  target_compile_options(relayliftlib PUBLIC /W4 /utf-8 /permissive-)
else()
  target_compile_options(relayliftlib PUBLIC -Wall -Wextra)
endif()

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

# The tests drive the simulation directly and the real window offscreen.
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  enable_testing()
  qt_add_executable(relaylift_tests tests/relaylift_tests.cpp tests/harness.h)
  target_link_libraries(relaylift_tests PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,relayliftlib>" Qt6::Test)
  add_test(NAME relaylift_tests COMMAND relaylift_tests)
  set_tests_properties(relaylift_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()