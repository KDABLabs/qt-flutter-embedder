# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group
# company <info@kdab.com> Author: Sérgio Martins <sergio.martins@kdab.com>
# SPDX-License-Identifier: GPL-3.0-only Contact KDAB at <info@kdab.com> for
# commercial licensing options.

find_package(Qt6 6.6 NO_MODULE REQUIRED COMPONENTS Test)

add_executable(tst_surfaceformat tst_surfaceformat.cpp)
target_link_libraries(tst_surfaceformat qtembedder_core Qt6::Test)
add_test(NAME tst_surfaceformat COMMAND tst_surfaceformat)
set_tests_properties(tst_surfaceformat PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Embedder::runFlutter() expects <project>/build/flutter_assets
set(BUTTON_APP_DIR "${CMAKE_CURRENT_BINARY_DIR}/button_app")
set(BUTTON_APP_KERNEL "${BUTTON_APP_DIR}/build/flutter_assets/kernel_blob.bin")
add_custom_command(
  OUTPUT "${BUTTON_APP_KERNEL}"
  COMMAND "${FLUTTER_EXE}" build bundle --debug
          "--asset-dir=${BUTTON_APP_DIR}/build/flutter_assets"
  DEPENDS button_app/lib/main.dart button_app/pubspec.yaml
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/button_app"
  COMMENT "Building the button_app flutter bundle"
  VERBATIM)
add_custom_target(button_app_bundle DEPENDS "${BUTTON_APP_KERNEL}")
# Concurrent flutter invocations block on the SDK lock
add_dependencies(button_app_bundle flutter_precache)

add_executable(tst_buttonclick tst_buttonclick.cpp)
target_link_libraries(tst_buttonclick qtembedder_core Qt6::Test)
target_compile_definitions(
  tst_buttonclick PRIVATE BUTTON_APP_DIR="${BUTTON_APP_DIR}"
                          FLUTTER_ICUDTL="${CMAKE_BINARY_DIR}/icudtl.dat")
# qtembedder copies icudtl.dat to the build dir
add_dependencies(tst_buttonclick button_app_bundle qtembedder)

# Not using the offscreen QPA: it creates GLX contexts, while the flutter engine crashes without EGL
find_program(XVFB_RUN_EXE xvfb-run)
if(XVFB_RUN_EXE)
  add_test(NAME tst_buttonclick COMMAND "${XVFB_RUN_EXE}" -a $<TARGET_FILE:tst_buttonclick>)
  set_tests_properties(
    tst_buttonclick PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;QT_XCB_GL_INTEGRATION=xcb_egl"
                               TIMEOUT 60)
else()
  message(WARNING "xvfb-run not found, tst_buttonclick won't be run by ctest")
endif()
