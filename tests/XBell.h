/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <memory>

/// Counts how many times the X server's bell rang.
/// Has its own file as the Xlib macros conflict with Qt.
class XBell
{
public:
    XBell();
    ~XBell();

    bool isValid() const;
    int count();

private:
    struct Private;
    std::unique_ptr<Private> d;
};
