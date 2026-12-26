/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include "NativeWindow.h"

#include <Qt>
#include <QtTypes>

class QKeyEvent;
class QPointF;

namespace KDAB {

/// Shows a view that's rendered offscreen, answering what its hidden FlutterWindow can't
class ViewHost
{
public:
    virtual ~ViewHost() = default;

    virtual qreal pixelRatio() const = 0;
    virtual bool isShown() const = 0;
    virtual bool isFocused() const = 0;
    virtual void setViewCursor(Qt::CursorShape) = 0;
    virtual QtEmbedderWindowPosition mapToNativeWindow(QPointF viewPosition) const = 0;

    /// Flutter didn't use this key
    virtual void returnKey(QKeyEvent &) = 0;

    /// The view is now shown by another host
    virtual void viewTaken() = 0;
};
}
