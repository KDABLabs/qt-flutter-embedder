#!/usr/bin/env python3
# This file is part of qt-flutter-embedder.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
# Author: Sérgio Martins <sergio.martins@kdab.com>
#
# SPDX-License-Identifier: GPL-3.0-only
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.

"""Checks that the test tags and TRACEABILITY.md agree."""

# INFRA-008

import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).parent.parent)
TAG = re.compile(r"^\s*(?://|#) ([A-Z]+-\d{3})$")
SLOT = re.compile(r"^\s*void (\w+)\(\)")
FIXTURES = {"initTestCase", "cleanupTestCase", "init", "cleanup"}
STATUSES = {"done", "partial", "todo"}

errors = []


def read_table():
    table = {}
    for line in (ROOT / "TRACEABILITY.md").read_text(encoding="utf-8").splitlines():
        if not re.match(r"\| [A-Z]+-\d", line):
            continue
        cells = [cell.strip() for cell in line.strip("|").split("|")]
        if len(cells) != 5:
            errors.append(f"{cells[0]}: expected 5 columns, got {len(cells)}")
            continue
        feature, _, status, _, tests = cells
        if feature in table:
            errors.append(f"{feature}: duplicate ID")
        if status not in STATUSES:
            errors.append(f"{feature}: unknown status '{status}'")
        table[feature] = set(re.findall(r"`([^`]+)`", tests))
    return table


def read_tags():
    tags = {}
    tests = ROOT / "tests"
    for path in [*sorted(tests.glob("tst_*.cpp")), *sorted(tests.glob("test_*.sh")), *sorted(tests.glob("check_*.py"))]:
        name = path.relative_to(ROOT).as_posix()
        in_slots = False
        tagged = False
        for line in path.read_text(encoding="utf-8").splitlines():
            if tag := TAG.match(line):
                tags.setdefault(tag[1], set()).add(name)
                tagged = True
                continue
            if re.match(r"^\s*(public|protected|private)\b.*:$", line):
                in_slots = "Q_SLOTS" in line
            elif in_slots and (slot := SLOT.match(line)):
                is_test = slot[1] not in FIXTURES and not slot[1].endswith("_data")
                if is_test and not tagged:
                    errors.append(f"{name}: {slot[1]}() has no tag")
            tagged = False
    return tags


table = read_table()
tags = read_tags()

if not table:
    errors.append("TRACEABILITY.md has no features")

for feature in sorted(tags.keys() - table.keys()):
    errors.append(f"{feature}: tagged in {', '.join(sorted(tags[feature]))} but not in TRACEABILITY.md")

for feature, listed in table.items():
    tagged_in = tags.get(feature, set())
    for name in sorted(listed - tagged_in):
        errors.append(f"{feature}: TRACEABILITY.md lists {name}, which has no such tag")
    for name in sorted(tagged_in - listed):
        errors.append(f"{feature}: tagged in {name}, which TRACEABILITY.md doesn't list")

for error in errors:
    print(error, file=sys.stderr)
sys.exit(bool(errors))
