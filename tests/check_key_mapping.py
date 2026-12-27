#!/usr/bin/env python3
# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
# Author: Sérgio Martins <sergio.martins@kdab.com>
#
# SPDX-License-Identifier: GPL-3.0-only
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.

"""Checks that our copy of Flutter's key tables is the same as in the submodule."""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).parent.parent
OURS = ROOT / "src/3rdparty/flutter/key_mapping.cpp"
FLUTTERS = ROOT / "3rdparty/flutter/engine/src/flutter/shell/platform/linux/fl_key_mapping.g.cc"
TABLES = ("xkb_to_physical_key_map", "gtk_keyval_to_logical_key_map")


def read_table(path, name):
    match = re.search(rf"std::map<uint64_t, uint64_t> {name} = \{{\n(.*?)^\}};", path.read_text(encoding="utf-8"), re.M | re.S)
    entries = re.findall(r"^\s*(\{0x\w+, 0x\w+\},.*)$", match[1], re.M) if match else []
    if not entries:
        sys.exit(f"{path}: {name} not found")
    return entries


# INPUT-007
def check_tables():
    differences = []
    for name in TABLES:
        ours = read_table(OURS, name)
        flutters = read_table(FLUTTERS, name)
        differences += [f"{name}: missing {entry}" for entry in flutters if entry not in ours]
        differences += [f"{name}: not in Flutter's {entry}" for entry in ours if entry not in flutters]
    return differences


differences = check_tables()
for difference in differences:
    print(difference, file=sys.stderr)
if differences:
    print(f"Copy the tables of {FLUTTERS.relative_to(ROOT)} to {OURS.relative_to(ROOT)}", file=sys.stderr)
sys.exit(bool(differences))
