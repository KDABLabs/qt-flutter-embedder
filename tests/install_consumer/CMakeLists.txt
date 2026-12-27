# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group
# company <info@kdab.com> Author: Sérgio Martins <sergio.martins@kdab.com>
# SPDX-License-Identifier: GPL-3.0-only Contact KDAB at <info@kdab.com> for
# commercial licensing options.

# Used by test_install.sh
cmake_minimum_required(VERSION 3.21)
project(install_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20) # EncodableValueWorkaround.h isn't needed by C++17
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON) # To find Qt

# Before the Quick one, to check that it doesn't need QtQuick
find_package(QtFlutterEmbedder REQUIRED)
if(TARGET Qt6::Quick OR TARGET KDAB::QtFlutterEmbedderQuick)
  message(FATAL_ERROR "QtQuick should only be needed by the Quick component")
endif()
add_executable(widget_consumer main.cpp)
target_link_libraries(widget_consumer KDAB::QtFlutterEmbedder)

find_package(QtFlutterEmbedder REQUIRED COMPONENTS Quick)
add_executable(quick_consumer main.cpp)
target_compile_definitions(quick_consumer PRIVATE USE_QUICK)
target_link_libraries(quick_consumer KDAB::QtFlutterEmbedderQuick)

install(TARGETS widget_consumer quick_consumer)
install(IMPORTED_RUNTIME_ARTIFACTS KDAB::FlutterEngine)
install(FILES "${QtFlutterEmbedder_ICUDTL}" DESTINATION share)
