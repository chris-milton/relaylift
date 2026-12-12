cmake_minimum_required(VERSION 3.21)
project(relaylift LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Multimedia Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB relaylift_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM relaylift_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(relaylift_core STATIC ${relaylift_sources})

# The QML, compiled ahead of time (qmlcachegen) so the window isn't parsed
# from source at every start. They're served from qrc:/relaylift/.
file(GLOB relaylift_qml CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} src/*.qml)
foreach(qml ${relaylift_qml})
  get_filename_component(name ${qml} NAME)
  set_source_files_properties(${qml} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
qt_add_qml_module(relaylift_core
  URI relaylift
  VERSION 1.0
  NO_PLUGIN
  RESOURCE_PREFIX /
  QML_FILES ${relaylift_qml})
target_include_directories(relaylift_core PUBLIC src)
target_link_libraries(relaylift_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
if(MSVC)
  target_compile_options(relaylift_core PUBLIC /W4 /utf-8 /permissive-)
else()
  target_compile_options(relaylift_core PUBLIC -Wall -Wextra)
endif()

add_executable(relaylift src/main.cpp src/resources.qrc)
target_link_libraries(relaylift PRIVATE relaylift_core)

# With a static Qt (bin\package.ps1 builds with one), the exe stands alone:
# Qt's QML plugins the window imports are linked in, and so is MinGW's
# runtime, leaving only DLLs every Windows has.
get_target_property(qt_core_type Qt6::Core TYPE)
if(qt_core_type STREQUAL "STATIC_LIBRARY")
  qt_import_qml_plugins(relaylift PATH_TO_SCAN ${CMAKE_SOURCE_DIR}/src)
  # The window draws everything itself and fetches nothing: no image formats,
  # TLS or network status plugins.
  qt_import_plugins(relaylift EXCLUDE_BY_TYPE imageformats iconengines tls networkinformation)
  if(MINGW)
    include(cmake/StaticWindows.cmake)
    static_windows_executable(relaylift)
  endif()
endif()
# On Windows it is a windowed app, with no console behind it, and carries
# its icon as a resource: share/relaylift.ico, rendered from the SVG, unless
# RELAYLIFT_ICON names another.
if(WIN32)
  set_target_properties(relaylift PROPERTIES WIN32_EXECUTABLE ON)
  if(NOT RELAYLIFT_ICON AND EXISTS ${CMAKE_SOURCE_DIR}/share/relaylift.ico)
    set(RELAYLIFT_ICON ${CMAKE_SOURCE_DIR}/share/relaylift.ico)
  endif()
  if(RELAYLIFT_ICON)
    file(WRITE ${CMAKE_BINARY_DIR}/relaylift.rc "IDI_ICON1 ICON \"${RELAYLIFT_ICON}\"\n")
    target_sources(relaylift PRIVATE ${CMAKE_BINARY_DIR}/relaylift.rc)
  endif()
endif()

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(relaylift_tests tests/relaylift_tests.cpp src/resources.qrc)
target_link_libraries(relaylift_tests PRIVATE relaylift_core Qt6::Test)
add_test(NAME relaylift_tests COMMAND relaylift_tests)
set_tests_properties(relaylift_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

if(WIN32)
  # On Windows, `cmake --install build --prefix <folder>` lays out a portable
  # folder; bin\package.ps1 then adds the Qt DLLs beside the exe.
  install(TARGETS relaylift RUNTIME DESTINATION .)
  install(FILES LICENSE DESTINATION . RENAME LICENSE.txt)
else()
  # `cmake --install build --prefix ~/.local` puts the app in the launcher
  # before it is packaged; a package installs the same files under /usr.
  include(GNUInstallDirs)
  install(TARGETS relaylift RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES share/relaylift.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES share/relaylift.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/relaylift)
endif()