/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QtCompilerDetection>

#include <cstdint>

extern "C" {

/// A position in the client area of a native window, in physical pixels
struct QtEmbedderWindowPosition
{
    int64_t window; ///< The WId. 0 if the view isn't shown.
    double x;
    double y;
};

/// Says where a position in a view, in physical pixels, is in the native window that shows the view.
/// It's for Dart code, which looks it up with DynamicLibrary.process(). engineId is PlatformDispatcher.engineId.
/// Can be called from any thread. Waits for the main one, for up to a second.
Q_DECL_EXPORT QtEmbedderWindowPosition QtEmbedderMapToNativeWindow(int64_t engineId, int64_t viewId, double x, double y);
}
