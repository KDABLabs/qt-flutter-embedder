#!/bin/bash
# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
# Author: Sérgio Martins <sergio.martins@kdab.com>
#
# SPDX-License-Identifier: GPL-3.0-only
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.

# Builds and runs install_consumer against an installed copy of the embedder.
# usage: test_install.sh <build dir> <flutter project dir> <cmake arguments for the consumer...>

# API-007

set -e

TESTS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$1"
PROJECT_DIR="$2"
shift 2

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

cmake --install "$BUILD_DIR" --prefix "$TMP_DIR/original" > /dev/null
mv "$TMP_DIR/original" "$TMP_DIR/moved"

if grep -rF --include='*.cmake' -e "$TMP_DIR/original" -e "$(dirname "$TESTS_DIR")" -e "$BUILD_DIR" "$TMP_DIR/moved"; then
    echo "The installed files can't be moved, or need the source or build directory"
    exit 1
fi

cmake -S "$TESTS_DIR/install_consumer" -B "$TMP_DIR/build" "-DCMAKE_PREFIX_PATH=$TMP_DIR/moved" "$@"
cmake --build "$TMP_DIR/build"
cmake --install "$TMP_DIR/build" --prefix "$TMP_DIR/app"

# The apps have their own copy of what they need
rm -r "$TMP_DIR/moved" "$TMP_DIR/build"

for app in widget_consumer quick_consumer; do
    echo "Running $app"
    "$TMP_DIR/app/bin/$app" "$PROJECT_DIR"
done
