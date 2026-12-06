cmake_minimum_required(VERSION 3.21)
project(relaylift LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Multimedia Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB relaylift_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM relaylift_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(relaylift_core STATIC ${relaylift_sources})
target_include_directories(relaylift_core PUBLIC src)
target_link_libraries(relaylift_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
target_compile_options(relaylift_core PUBLIC -Wall -Wextra)

add_executable(relaylift src/main.cpp src/resources.qrc)
target_link_libraries(relaylift PRIVATE relaylift_core)

# The Windows build (bin/windows) is a windowed app, with no console behind
# it, and carries its icon, rendered from the SVG, as a resource.
if(WIN32)
  set_target_properties(relaylift PROPERTIES WIN32_EXECUTABLE ON)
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

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS relaylift RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/relaylift.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/relaylift.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/relaylift)
