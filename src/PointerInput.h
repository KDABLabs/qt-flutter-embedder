/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QList>
#include <QPointF>

#include <embedder.h>

#include <optional>
#include <string>

class QEvent;
class QMouseEvent;
class QNativeGestureEvent;
class QWheelEvent;

namespace KDAB {
class Embedder;
class FlutterWindow;

/// Sends the mouse and trackpad events to Flutter.
/// There's one per engine, as the engine's pointer state is shared by all views,
/// and its debug build aborts if the events don't follow it.
class PointerInput
{
public:
    explicit PointerInput(Embedder &);

    void handleMouseEvent(const FlutterWindow &, const QMouseEvent &);
    void handleWheelEvent(const FlutterWindow &, const QWheelEvent &);
    /// Skips the platform views
    void sendWheelEvent(const FlutterWindow &, const QWheelEvent &);
    void handleGestureEvent(const FlutterWindow &, const QNativeGestureEvent &);
    void handleEnter(const FlutterWindow &, QPointF pos);
    void handleLeave(const FlutterWindow &);
    /// The press was taken over by something else, so it isn't a click
    void cancelMouse(const FlutterWindow &);

    /// Returns the button that was pressed at the given time, in milliseconds since the engine's epoch.
    /// Platform views only get the time, and possibly after other events, as gestures are disambiguated first.
    Qt::MouseButton buttonPressedAt(int64_t time) const;

    bool isPressed() const;
    /// Returns whether Flutter is in the middle of a trackpad scroll
    bool isPanning() const;

private:
    /// Adds the pointer to the window's view, unless it's already there
    void addMouse(const FlutterWindow &, QPointF pos);
    void removeMouse();

    void startPanZoom(const FlutterWindow &, QPointF pos);
    void updatePanZoom();
    void endPanZoom();

    FlutterPointerEvent mouseEvent(FlutterPointerPhase) const;
    FlutterPointerEvent panZoomEvent(FlutterPointerPhase) const;
    void send(const FlutterPointerEvent &);
    void setCursor(const std::string &kind);

    // Both in physical pixels
    struct Mouse
    {
        FlutterViewId view;
        QPointF pos;
        bool down = false;
        bool left = false; // The window, while a button was pressed
    };

    struct PanZoom
    {
        FlutterViewId view;
        QPointF pos;
        QPointF pan;
        double scale = 1;
        double rotation = 0; // In radians
    };

    Embedder &m_embedder;
    std::optional<Mouse> m_mouse;
    std::optional<PanZoom> m_panZoom;

    struct Press
    {
        int64_t time;
        Qt::MouseButton button;
    };
    QList<Press> m_lastPresses;
};
}
