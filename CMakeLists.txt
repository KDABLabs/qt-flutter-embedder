# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group
# company <info@kdab.com> Author: Sérgio Martins <sergio.martins@kdab.com>
# SPDX-License-Identifier: GPL-3.0-only Contact KDAB at <info@kdab.com> for
# commercial licensing options.

cmake_minimum_required(VERSION 3.21)
project(QtFlutterEmbedder)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(DEVELOPER_BUILD "Enable DEVELOPER_BUILD (tests, helper code, etc)" OFF)
option(USE_PREBUILT_ENGINE "Uses the engine in engine_binaries/ instead of building it (requires running download_engine.sh)" ON)
option(ENABLE_ASAN "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(ENABLE_TSAN "Build with ThreadSanitizer" OFF)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/flutter/README.md")
  message(FATAL_ERROR "Missing required Flutter submodule. Please run: git submodule update --init")
endif()

set(CMAKE_CXX_STANDARD 23)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIRS ON)

find_package(Qt6 6.12 NO_MODULE REQUIRED COMPONENTS Widgets OpenGL GuiPrivate Quick)

if(MSVC)
  # Windows is not tested, this probably doesn't work
  set(FLUTTER_ENGINE_LIBRARY flutter_engine.lib)
else()

  set(ENGINE_FILENAME libflutter_engine${CMAKE_SHARED_LIBRARY_SUFFIX})

  if (USE_PREBUILT_ENGINE)
    set(HELPER_SCRIPT download_engine.sh)
    if(QT_EMBEDDER_AOT)
        set(FLUTTER_ENGINE_LIBRARY
            ${CMAKE_SOURCE_DIR}/engine_binaries/rel/${ENGINE_FILENAME}
        )
    else()
        set(FLUTTER_ENGINE_LIBRARY
            ${CMAKE_SOURCE_DIR}/engine_binaries/dbg_unopt/${ENGINE_FILENAME}
        )
    endif()
  else()
    set(HELPER_SCRIPT build_engine.sh)
    if(QT_EMBEDDER_AOT)
        # We're only building engine for debug, for now
        message(FATAL_ERROR "AOT mode is not supported for building the engine from source. Please use USE_PREBUILT_ENGINE=ON with QT_EMBEDDER_AOT=ON or disable AOT mode.")
    else()
        set(FLUTTER_ENGINE_LIBRARY
            ${CMAKE_SOURCE_DIR}/3rdparty/flutter/engine/src/out/host_debug_unopt/${ENGINE_FILENAME}
        )
    endif()
  endif()
endif()

message("FLUTTER_ENGINE_LIBRARY=${FLUTTER_ENGINE_LIBRARY}}")

if(NOT EXISTS ${FLUTTER_ENGINE_LIBRARY})
  message(
    FATAL_ERROR
      "Could not find ${FLUTTER_ENGINE_LIBRARY}. Did you run ${HELPER_SCRIPT} ?"
  )
endif()

if(ENABLE_ASAN AND ENABLE_TSAN)
  message(FATAL_ERROR "ENABLE_ASAN, which includes UBSan, and ENABLE_TSAN can't be used together")
endif()

if(ENABLE_ASAN)
  add_compile_options(-fsanitize=address -fsanitize=undefined -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address -fsanitize=undefined)
endif()

if(ENABLE_TSAN)
  add_compile_options(-fsanitize=thread)
  add_link_options(-fsanitize=thread)
endif()

add_library(
  flutter_common_client_wrapper STATIC
  3rdparty/flutter/engine/src/flutter/shell/platform/common/client_wrapper/plugin_registrar.cc
  3rdparty/flutter/engine/src/flutter/shell/platform/common/client_wrapper/core_implementations.cc
  3rdparty/flutter/engine/src/flutter/shell/platform/common/client_wrapper/standard_codec.cc
  3rdparty/flutter/engine/src/flutter/shell/platform/common/client_wrapper/engine_method_result.cc
  3rdparty/flutter/engine/src/flutter/shell/platform/common/client_wrapper/engine_method_result.cc
  3rdparty/flutter/engine/src/flutter/shell/platform/common/incoming_message_dispatcher.cc)

set(FLUTTER_PLATFORM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/flutter/engine/src/flutter/shell/platform")
set(INSTALL_HEADERS_DIR "${CMAKE_INSTALL_INCLUDEDIR}/qt-flutter-embedder")

target_include_directories(
  flutter_common_client_wrapper
  PUBLIC "$<BUILD_INTERFACE:${FLUTTER_PLATFORM_DIR}/common/public>"
         "$<BUILD_INTERFACE:${FLUTTER_PLATFORM_DIR}/embedder>"
         "$<BUILD_INTERFACE:${FLUTTER_PLATFORM_DIR}/common>"
         "$<BUILD_INTERFACE:${FLUTTER_PLATFORM_DIR}/common/client_wrapper>"
         "$<BUILD_INTERFACE:${FLUTTER_PLATFORM_DIR}/common/client_wrapper/include>"
         "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/flutter/engine/src>"
         "$<INSTALL_INTERFACE:${INSTALL_HEADERS_DIR}>")

set(WORKAROUND_HEADER
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>$<INSTALL_INTERFACE:$<INSTALL_PREFIX>/${INSTALL_HEADERS_DIR}/QtFlutterEmbedder>/EncodableValueWorkaround.h")
target_compile_options(flutter_common_client_wrapper
                       PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:SHELL:-include \"${WORKAROUND_HEADER}\">")

# Imported targets can't be exported, so the installed one is created by cmake/QtFlutterEmbedderConfig.cmake.in
add_library(KDAB::FlutterEngine SHARED IMPORTED)
set_target_properties(KDAB::FlutterEngine PROPERTIES IMPORTED_LOCATION "${FLUTTER_ENGINE_LIBRARY}")

add_library(qtembedder_core STATIC src/Embedder.cpp src/FlutterWindow.cpp src/FlutterWidget.cpp src/TextInput.cpp src/PointerInput.cpp src/InputQueue.cpp src/QuitHandler.cpp
                                   src/PlatformChannel.cpp src/DesktopMessenger.cpp src/OffscreenTarget.cpp
                                   src/TextureRegistry.cpp src/ExternalTexture.cpp
                                   src/3rdparty/flutter/key_mapping.cpp)

add_library(KDAB::QtFlutterEmbedder ALIAS qtembedder_core)
set_target_properties(qtembedder_core PROPERTIES EXPORT_NAME QtFlutterEmbedder)

target_include_directories(qtembedder_core PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>")
target_link_libraries(
  qtembedder_core
  PUBLIC Qt6::Widgets Qt6::OpenGL KDAB::FlutterEngine flutter_common_client_wrapper
  PRIVATE Qt6::GuiPrivate)

if(NOT APPLE)
  target_link_libraries(qtembedder_core PUBLIC EGL)
endif()

if(UNIX AND NOT APPLE)
  # Dart looks it up in the executable
  target_link_options(qtembedder_core INTERFACE "LINKER:--export-dynamic-symbol=QtEmbedderMapToNativeWindow")
endif()

# Separate, so that QWidget applications don't need QtQuick
add_library(qtembedder_quick STATIC src/FlutterItem.cpp)
add_library(KDAB::QtFlutterEmbedderQuick ALIAS qtembedder_quick)
set_target_properties(qtembedder_quick PROPERTIES EXPORT_NAME QtFlutterEmbedderQuick)
target_link_libraries(qtembedder_quick PUBLIC qtembedder_core Qt6::Quick)

add_executable(qtembedder main.cpp)
target_link_libraries(qtembedder qtembedder_core qtembedder_quick)

target_compile_definitions(qtembedder
                           PRIVATE FLUTTER_ICUDTL_DIR="${CMAKE_BINARY_DIR}")

if(DEVELOPER_BUILD)
  target_compile_definitions(qtembedder PRIVATE DEVELOPER_BUILD)
endif()

# ICU
find_program(FLUTTER_EXE flutter REQUIRED)
get_filename_component(FLUTTER_SDK_PATH ${FLUTTER_EXE} PATH)
message(STATUS "Flutter SDK: ${FLUTTER_SDK_PATH}")
file(GLOB_RECURSE ICUDTL "${FLUTTER_SDK_PATH}/icudtl.dat")
message(STATUS "flutter icudtl.dat file: ${ICUDTL}")
if(ICUDTL)
  add_custom_command(
    TARGET qtembedder
    PRE_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy ${ICUDTL} ${CMAKE_BINARY_DIR}
    COMMENT "Copying icudtl.dat to ${CMAKE_BINARY_DIR}")
else()
  message(FATAL_ERROR "icudtl.dat not found! Try running: flutter precache --linux")
endif()

if(QT_EMBEDDER_AOT)
  target_compile_definitions(qtembedder_core PRIVATE FLUTTER_AOT)
endif()

add_custom_target(
  flutter_precache
  COMMAND flutter config --no-analytics
  COMMAND flutter precache --linux
  COMMENT "Configuring Flutter: disabling analytics and precaching Linux dependencies"
  VERBATIM
)

add_dependencies(qtembedder flutter_precache)

set(INSTALL_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/QtFlutterEmbedder")
set(INSTALL_DATA_DIR "${CMAKE_INSTALL_DATADIR}/qt-flutter-embedder")
get_filename_component(ENGINE_LIBRARY_NAME "${FLUTTER_ENGINE_LIBRARY}" NAME)

install(TARGETS qtembedder_core flutter_common_client_wrapper EXPORT QtFlutterEmbedderTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(TARGETS qtembedder_quick EXPORT QtFlutterEmbedderQuickTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(PROGRAMS "${FLUTTER_ENGINE_LIBRARY}" DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES ${ICUDTL} DESTINATION ${INSTALL_DATA_DIR})

install(FILES src/Embedder.h src/EncodableValueWorkaround.h src/ExternalTexture.h src/FlutterItem.h src/FlutterWidget.h
              src/FlutterWindow.h src/NativeWindow.h
        DESTINATION ${INSTALL_HEADERS_DIR}/QtFlutterEmbedder)
install(FILES "${FLUTTER_PLATFORM_DIR}/embedder/embedder.h" DESTINATION ${INSTALL_HEADERS_DIR})
install(DIRECTORY "${FLUTTER_PLATFORM_DIR}/common/public/"
                  "${FLUTTER_PLATFORM_DIR}/common/client_wrapper/include/"
        DESTINATION ${INSTALL_HEADERS_DIR} FILES_MATCHING PATTERN "*.h"
        PATTERN "*plugin_regist*" EXCLUDE) # Not supported yet

install(EXPORT QtFlutterEmbedderTargets NAMESPACE KDAB:: DESTINATION ${INSTALL_CMAKE_DIR})
install(EXPORT QtFlutterEmbedderQuickTargets NAMESPACE KDAB:: DESTINATION ${INSTALL_CMAKE_DIR})
configure_package_config_file(
  cmake/QtFlutterEmbedderConfig.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/QtFlutterEmbedderConfig.cmake"
  INSTALL_DESTINATION ${INSTALL_CMAKE_DIR}
  PATH_VARS CMAKE_INSTALL_LIBDIR INSTALL_DATA_DIR)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/QtFlutterEmbedderConfig.cmake" DESTINATION ${INSTALL_CMAKE_DIR})

if(DEVELOPER_BUILD AND NOT QT_EMBEDDER_AOT)
  enable_testing()
  add_subdirectory(tests)
endif()
