# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.21)
project(candyroute VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
option(CR_BUILD_TESTS "Build the tests" ON)

include(GNUInstallDirs)
find_package(Threads REQUIRED)
find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Gui Network Qml Quick)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# ---- the engine: measuring, deciding, reading the system. No Qt.
add_library(cr_core STATIC src/core/keys.cpp src/core/prober.cpp src/core/selector.cpp src/core/stats.cpp
                           src/core/system.cpp src/core/trace.cpp src/core/wgconf.cpp)
target_include_directories(cr_core PUBLIC src)
target_link_libraries(cr_core PUBLIC Threads::Threads OpenSSL::Crypto)

# ---- the root helper (started through polkit, only while optimizing)
add_executable(candyroute-helper src/helper/main.cpp src/core/wgconf.cpp)
target_include_directories(candyroute-helper PRIVATE src)

# ---- the benchmark tool
add_executable(candyroute-bench src/cli/main.cpp)
target_link_libraries(candyroute-bench PRIVATE cr_core)

# ---- the app
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
add_library(cr_app STATIC
  src/app/background.cpp src/app/library.cpp src/app/look.cpp src/app/optimizer.cpp src/app/phases.cpp src/app/painters.cpp src/app/servers.cpp src/app/shell.cpp src/app/store.cpp
  src/app/background.h src/app/library.h src/app/look.h src/app/optimizer.h src/app/painters.h src/app/servers.h src/app/shell.h src/app/store.h)
target_link_libraries(cr_app PUBLIC cr_core Qt6::Core Qt6::DBus Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick)
target_compile_definitions(cr_app PUBLIC CR_VERSION="${PROJECT_VERSION}"
  CR_HELPER="${CMAKE_INSTALL_FULL_LIBDIR}/candyroute/candyroute-helper")
add_executable(candyroute src/app/main.cpp resources.qrc)
target_link_libraries(candyroute PRIVATE cr_app)

install(TARGETS candyroute candyroute-bench RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS candyroute-helper RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/candyroute)
configure_file(packaging/org.candyroute.policy.in org.candyroute.policy @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.candyroute.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
install(FILES packaging/candyroute.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/icons/candyroute.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(px 32 48 64 128 256)
  install(FILES packaging/icons/${px}.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${px}x${px}/apps RENAME candyroute.png)
endforeach()
install(PROGRAMS relay/setup-relay.sh DESTINATION ${CMAKE_INSTALL_DATADIR}/candyroute)

if(CR_BUILD_TESTS)
  enable_testing()
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  add_executable(test_core tests/test_core.cpp)
  target_link_libraries(test_core PRIVATE cr_core)
  add_test(NAME core COMMAND test_core)
  add_executable(test_app tests/test_app.cpp resources.qrc)
  target_link_libraries(test_app PRIVATE cr_app Qt6::Test)
  add_test(NAME app COMMAND test_app)
  add_executable(test_ui tests/test_ui.cpp resources.qrc)
  target_link_libraries(test_ui PRIVATE cr_app Qt6::Test)
  foreach(part pages sizes looks1 looks2 looks3 clicks)
    add_test(NAME ui-${part} COMMAND test_ui ${part})
    list(APPEND ui ui-${part})
  endforeach()
  set_tests_properties(app ${ui} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
