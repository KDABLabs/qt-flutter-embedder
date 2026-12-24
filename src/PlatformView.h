/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QByteArray>
#include <QCursor>
#include <QEvent>
#include <QEventPoint>
#include <QList>
#include <QPointF>
#include <QSizeF>

#include <cstdint>
#include <functional>
#include <memory>

namespace KDAB {
class Embedder;

/// Input for a platform view, in its logical coordinates
struct PlatformViewInput
{
    struct Point
    {
        int id = 0;
        QPointF pos;
        qreal pressure = 1;
        QEventPoint::State state = QEventPoint::State::Unknown;
    };

    ulong timestamp = 0; // In milliseconds
    bool isCanceled = false; // The points don't have a state in this case
    Qt::MouseButton mouseButton = Qt::NoButton; // The one that started it. Not set for touch.
    QList<Point> points; // Only one for the mouse
};

/// Content made in C++, shown by Flutter's AndroidView widget through a texture.
/// See QmlPlatformView for a ready-made one.
class PlatformView
{
public:
    struct Args
    {
        QSizeF size; // In logical pixels
        qreal pixelRatio = 1;
        QByteArray creationParams; // Encoded with the widget's creationParamsCodec
    };

    PlatformView() = default;
    virtual ~PlatformView() = default;

    /// The texture to show, such as ExternalTexture::id()
    virtual int64_t textureId() const = 0;

    /// Flutter stretches the texture if it isn't updated before returning
    virtual void resize(QSizeF, qreal pixelRatio) = 0;

    virtual void handleInput(const PlatformViewInput &) = 0;

    /// Handles hover (a QMouseEvent without buttons), wheel, leave, focus, key and input method events.
    /// The positions are in its logical coordinates. Flutter gets the wheel and key events that aren't accepted.
    virtual void handleEvent(QEvent &ev)
    {
        ev.ignore();
    }

    /// The cursor to show while the mouse is over the view
    virtual QCursor cursor() const
    {
        return {};
    }

    // For the view to call. Both are set after it's created.
    std::function<void()> cursorChanged;
    std::function<void()> focusRequested;

private:
    Q_DISABLE_COPY_MOVE(PlatformView)
};

/// Returns nullptr if the view can't be created
using PlatformViewFactory = std::function<std::unique_ptr<PlatformView>(Embedder &, const PlatformView::Args &)>;
}
