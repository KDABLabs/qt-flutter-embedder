// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the src/3rdparty/flutter/LICENSE file.

#pragma once

#include <cstdint>
#include <map>

/// Maps XKB key codes to Flutter's physical keys
extern std::map<uint64_t, uint64_t> xkb_to_physical_key_map;

/// Maps keysyms, which have the same values as GDK's keyvals, to Flutter's logical keys
extern std::map<uint64_t, uint64_t> gtk_keyval_to_logical_key_map;
