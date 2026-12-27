# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group
# company <info@kdab.com> Author: Sérgio Martins <sergio.martins@kdab.com>
# SPDX-License-Identifier: GPL-3.0-only Contact KDAB at <info@kdab.com> for
# commercial licensing options.

find_package(Qt6 6.12 NO_MODULE REQUIRED COMPONENTS Test)

add_executable(tst_surfaceformat tst_surfaceformat.cpp)
target_link_libraries(tst_surfaceformat qtembedder_core Qt6::Test)
add_test(NAME tst_surfaceformat COMMAND tst_surfaceformat)
set_tests_properties(tst_surfaceformat PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME check_traceability COMMAND Python3::Interpreter
                                         "${CMAKE_CURRENT_SOURCE_DIR}/check_traceability.py")
add_test(NAME check_key_mapping COMMAND Python3::Interpreter
                                        "${CMAKE_CURRENT_SOURCE_DIR}/check_key_mapping.py")

add_test(NAME test_download_engine COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/test_download_engine.sh")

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

# Not using the offscreen QPA: it creates GLX contexts, while the flutter engine crashes without EGL
find_program(XVFB_RUN_EXE xvfb-run)
if(NOT XVFB_RUN_EXE)
  message(WARNING "xvfb-run not found, the flutter tests won't be run by ctest")
endif()

# With SEPARATE_UI_THREAD it's also run without merged threads
function(add_button_app_test name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "SEPARATE_UI_THREAD" "" "")
  add_executable(${name} ${name}.cpp SanitizerOptions.cpp)
  target_link_libraries(${name} qtembedder_core Qt6::GuiPrivate Qt6::Test)
  target_compile_definitions(
    ${name} PRIVATE BUTTON_APP_DIR="${BUTTON_APP_DIR}"
                    FLUTTER_ICUDTL="${CMAKE_BINARY_DIR}/icudtl.dat")
  # qtembedder copies icudtl.dat to the build dir
  add_dependencies(${name} button_app_bundle qtembedder)
  if(XVFB_RUN_EXE)
    set(environment "QT_QPA_PLATFORM=xcb;QT_XCB_GL_INTEGRATION=xcb_egl")
    add_test(NAME ${name} COMMAND "${XVFB_RUN_EXE}" -a $<TARGET_FILE:${name}>)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${environment}" TIMEOUT 60)
    if(arg_SEPARATE_UI_THREAD)
      add_test(NAME ${name}_separate_ui_thread COMMAND "${XVFB_RUN_EXE}" -a $<TARGET_FILE:${name}>)
      set_tests_properties(${name}_separate_ui_thread
                           PROPERTIES ENVIRONMENT "${environment};SEPARATE_UI_THREAD=1" TIMEOUT 60)
    endif()
  endif()
endfunction()

add_button_app_test(tst_buttonclick)
add_button_app_test(tst_closewindow SEPARATE_UI_THREAD)
add_button_app_test(tst_shutdown)
add_button_app_test(tst_keyboard SEPARATE_UI_THREAD)
add_button_app_test(tst_textinput)
add_button_app_test(tst_pointer)
add_button_app_test(tst_image)
add_button_app_test(tst_viewfocus SEPARATE_UI_THREAD)
add_button_app_test(tst_lifecycle)
add_button_app_test(tst_widget)
add_button_app_test(tst_quit)
# It uses QGuiApplication, but QtTest casts qApp to QApplication
target_compile_options(tst_quit PRIVATE -fno-sanitize=vptr)
add_button_app_test(tst_texture)
add_button_app_test(tst_quick)
target_link_libraries(tst_quick qtembedder_quick)
add_button_app_test(tst_threading SEPARATE_UI_THREAD)
add_button_app_test(tst_channels SEPARATE_UI_THREAD)
add_button_app_test(tst_nativewindow SEPARATE_UI_THREAD)
target_link_libraries(tst_nativewindow qtembedder_quick)
add_button_app_test(tst_platform)
find_package(X11 REQUIRED)
target_sources(tst_platform PRIVATE XBell.cpp)
target_link_libraries(tst_platform X11::X11)

# The consumer isn't built with the sanitizers' flags, which the instrumented libraries need
if(XVFB_RUN_EXE AND NOT ENABLE_ASAN AND NOT ENABLE_TSAN)
  add_test(
    NAME test_install
    COMMAND
      "${XVFB_RUN_EXE}" -a "${CMAKE_CURRENT_SOURCE_DIR}/test_install.sh" "${CMAKE_BINARY_DIR}"
      "${BUTTON_APP_DIR}" -G "${CMAKE_GENERATOR}" "-DQt6_DIR=${Qt6_DIR}"
      "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}")
  set_tests_properties(
    test_install PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;QT_XCB_GL_INTEGRATION=xcb_egl"
                            TIMEOUT 120)
endif()
