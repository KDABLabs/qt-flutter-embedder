#!/bin/bash
# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
# Author: Sérgio Martins <sergio.martins@kdab.com>
#
# SPDX-License-Identifier: GPL-3.0-only
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.

# Runs download_engine.sh against a fake gh

# INFRA-010

set -e

SCRIPT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/download_engine.sh"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

mkdir "$TMP_DIR/bin" "$TMP_DIR/work"
cat > "$TMP_DIR/bin/gh" <<'GH'
#!/bin/bash
command="$1 $2"
tag="$3"
limit=30
while [ $# -gt 0 ]; do
    case "$1" in
    --limit | -L) limit="$2" ;;
    -p) archive="$2" ;;
    esac
    shift
done

case "$command" in
"release list")
    {
        for i in $(seq 40 -1 2); do
            printf '3.%s.1\t\tengine/tag-3.%s.1\t2026-01-01T00:00:00Z\n' "$i" "$i"
        done
        printf '3.1.10\t\tengine/tag-3.1.10\t2025-01-02T00:00:00Z\n'
        printf '3.1.1\t\tengine/tag-3.1.1\t2025-01-01T00:00:00Z\n'
    } | head -n "$limit"
    ;;
"release download")
    echo "$tag" > libflutter_engine.so
    tar cJf "$archive" libflutter_engine.so
    rm libflutter_engine.so
    ;;
esac
GH
chmod +x "$TMP_DIR/bin/gh"

cd "$TMP_DIR/work"
PATH="$TMP_DIR/bin:$PATH" "$SCRIPT" 3.1.1

for build in rel dbg_unopt; do
    tag="$(cat engine_binaries/$build/libflutter_engine.so)"
    if [ "$tag" != "engine/tag-3.1.1" ]; then
        echo "Error: $build came from '$tag'"
        exit 1
    fi
done
