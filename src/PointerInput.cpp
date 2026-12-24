/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "PointerInput.h"
#include "Embedder.h"
#include "FlutterWindow.h"
#include "PlatformViews.h"

#include <flutter/method_channel.h>
#include <flutter/standard_method_codec.h>

#include <QHash>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>

using namespace KDAB;

static constexpr int32_t s_mouseDevice = 0;
static constexpr int32_t s_trackpadDevice = 1;

// In logical pixels. Same as Flutter's GTK embedder, which took it from Chromium.
static constexpr double s_pixelsPerWheelStep = 53;

static QPointF wheelPixels(const QWheelEvent &ev)
{
    if (ev.angleDelta().isNull())
        return ev.pixelDelta();

    return QPointF(ev.angleDelta()) / QWheelEvent::DefaultDeltasPerStep * s_pixelsPerWheelStep;
}

/// The kinds are the ones in Flutter's SystemMouseCursors
static Qt::CursorShape cursorShape(const std::string &kind)
{
    // Qt has nothing for contextMenu, disappearing, zoomIn and zoomOut
    static const QHash<std::string, Qt::CursorShape> shapes = {
        { "alias", Qt::DragLinkCursor },
        { "allScroll", Qt::SizeAllCursor },
        { "cell", Qt::CrossCursor },
        { "click", Qt::PointingHandCursor },
        { "copy", Qt::DragCopyCursor },
        { "forbidden", Qt::ForbiddenCursor },
        { "grab", Qt::OpenHandCursor },
        { "grabbing", Qt::ClosedHandCursor },
        { "help", Qt::WhatsThisCursor },
        { "move", Qt::SizeAllCursor },
        { "noDrop", Qt::ForbiddenCursor },
        { "none", Qt::BlankCursor },
        { "precise", Qt::CrossCursor },
        { "progress", Qt::BusyCursor },
        { "resizeColumn", Qt::SplitHCursor },
        { "resizeDown", Qt::SizeVerCursor },
        { "resizeDownLeft", Qt::SizeBDiagCursor },
        { "resizeDownRight", Qt::SizeFDiagCursor },
        { "resizeLeft", Qt::SizeHorCursor },
        { "resizeLeftRight", Qt::SizeHorCursor },
        { "resizeRight", Qt::SizeHorCursor },
        { "resizeRow", Qt::SplitVCursor },
        { "resizeUp", Qt::SizeVerCursor },
        { "resizeUpDown", Qt::SizeVerCursor },
        { "resizeUpLeft", Qt::SizeFDiagCursor },
        { "resizeUpLeftDownRight", Qt::SizeFDiagCursor },
        { "resizeUpRight", Qt::SizeBDiagCursor },
        { "resizeUpRightDownLeft", Qt::SizeBDiagCursor },
        { "text", Qt::IBeamCursor },
        { "verticalText", Qt::IBeamCursor },
        { "wait", Qt::WaitCursor },
    };
    return shapes.value(kind, Qt::ArrowCursor);
}

PointerInput::PointerInput(Embedder &embedder)
    : m_embedder(embedder)
{
    flutter::MethodChannel<> channel(embedder.binaryMessenger(), "flutter/mousecursor",
                                     &flutter::StandardMethodCodec::GetInstance());
    channel.SetMethodCallHandler([this](const flutter::MethodCall<> &call,
                                        std::unique_ptr<flutter::MethodResult<>> result) {
        if (call.method_name() != "activateSystemCursor") {
            result->NotImplemented();
            return;
        }

        const auto args = std::get_if<flutter::EncodableMap>(call.arguments());
        const auto it = args ? args->find(flutter::EncodableValue("kind")) : flutter::EncodableMap::const_iterator();
        const auto kind = args && it != args->end() ? std::get_if<std::string>(&it->second) : nullptr;
        if (!kind) {
            result->Error("Bad Arguments", "Missing cursor kind");
            return;
        }

        setCursor(*kind);
        result->Success();
    });
}

void PointerInput::setCursor(const std::string &kind)
{
    // Flutter doesn't say which view it's for. Only the one with the mouse shows it, and it's sent again on enter.
    for (FlutterWindow *window : std::as_const(m_embedder.m_windows))
        window->setViewCursor(cursorShape(kind));

    // Possibly because something else is now under the mouse
    m_embedder.m_platformViews->updateHover();
}

void PointerInput::handleMouseEvent(const FlutterWindow &window, const QMouseEvent &ev)
{
    const bool isPress = ev.type() == QEvent::MouseButtonPress;
    const bool isRelease = ev.type() == QEvent::MouseButtonRelease;

    // The press was lost, or went to another window
    if (isRelease && !(m_mouse && m_mouse->view == window.id() && m_mouse->down))
        return;

    addMouse(window, ev.position());
    m_mouse->pos = ev.position() * window.viewPixelRatio();

    const bool wasDown = m_mouse->down;
    const bool isDown = ev.buttons() != Qt::NoButton && (wasDown || isPress);
    m_mouse->down = isDown;

    // Only the first press and the last release are kDown and kUp
    FlutterPointerEvent event = mouseEvent(wasDown && isDown ? kMove
                                               : wasDown     ? kUp
                                               : isDown      ? kDown
                                                             : kHover);

    // Both use the same bits
    static_assert(int(Qt::LeftButton) == kFlutterPointerButtonMousePrimary);
    static_assert(int(Qt::RightButton) == kFlutterPointerButtonMouseSecondary);
    static_assert(int(Qt::MiddleButton) == kFlutterPointerButtonMouseMiddle);
    static_assert(int(Qt::BackButton) == kFlutterPointerButtonMouseBack);
    static_assert(int(Qt::ForwardButton) == kFlutterPointerButtonMouseForward);
    event.buttons = isDown ? ev.buttons().toInt() : 0;
    send(event);

    if (event.phase == kDown) {
        m_lastPresses << Press { int64_t(event.timestamp / 1000), ev.button() };
        if (m_lastPresses.size() > 10)
            m_lastPresses.removeFirst();
    }

    if (isDown)
        return;

    if (m_mouse->left)
        removeMouse();
    else
        m_embedder.m_platformViews->mouseMoved(window, ev.position());
}

void PointerInput::handleWheelEvent(const FlutterWindow &window, const QWheelEvent &ev)
{
    if (!m_embedder.m_platformViews->handleWheelEvent(window, ev))
        sendWheelEvent(window, ev);
}

void PointerInput::sendWheelEvent(const FlutterWindow &window, const QWheelEvent &ev)
{
    // Only trackpads have phases, and not on X11, where they scroll like a wheel
    switch (ev.phase()) {
    case Qt::NoScrollPhase:
        break;
    case Qt::ScrollBegin:
        startPanZoom(window, ev.position());
        [[fallthrough]];
    case Qt::ScrollUpdate: {
        const QPointF delta = ev.pixelDelta().isNull() ? wheelPixels(ev) : QPointF(ev.pixelDelta());
        if (delta.isNull())
            return;
        startPanZoom(window, ev.position());
        m_panZoom->pan += delta * window.viewPixelRatio();
        updatePanZoom();
        return;
    }
    case Qt::ScrollMomentum: // Flutter does its own when the gesture ends
    case Qt::ScrollEnd:
        endPanZoom();
        return;
    }

    const QPointF delta = wheelPixels(ev) * window.viewPixelRatio();
    if (delta.isNull())
        return;

    addMouse(window, ev.position());
    m_mouse->pos = ev.position() * window.viewPixelRatio();

    // Flutter's deltas are how much to advance the scroll offset, so have the opposite sign
    FlutterPointerEvent event = mouseEvent(m_mouse->down ? kMove : kHover);
    event.signal_kind = kFlutterPointerSignalKindScroll;
    event.scroll_delta_x = -delta.x();
    event.scroll_delta_y = -delta.y();
    send(event);
}

void PointerInput::handleGestureEvent(const FlutterWindow &window, const QNativeGestureEvent &ev)
{
    switch (ev.gestureType()) {
    case Qt::BeginNativeGesture:
        startPanZoom(window, ev.position());
        return;
    case Qt::EndNativeGesture:
        endPanZoom();
        return;
    case Qt::ZoomNativeGesture:
        startPanZoom(window, ev.position());
        m_panZoom->scale *= 1 + ev.value();
        break;
    case Qt::RotateNativeGesture:
        startPanZoom(window, ev.position());
        m_panZoom->rotation += qDegreesToRadians(ev.value());
        break;
    case Qt::PanNativeGesture:
        startPanZoom(window, ev.position());
        m_panZoom->pan += ev.delta() * window.viewPixelRatio();
        break;
    default:
        return;
    }

    updatePanZoom();
}

void PointerInput::handleEnter(const FlutterWindow &window, QPointF pos)
{
    addMouse(window, pos);
    if (!m_mouse->down)
        m_embedder.m_platformViews->mouseMoved(window, pos);
}

void PointerInput::handleLeave(const FlutterWindow &window)
{
    if (m_panZoom && m_panZoom->view == window.id())
        endPanZoom();

    // The enter of the next window can come first
    if (!m_mouse || m_mouse->view != window.id())
        return;

    // Removing it would cancel the drag
    if (m_mouse->down)
        m_mouse->left = true;
    else
        removeMouse();
}

void PointerInput::cancelMouse(const FlutterWindow &window)
{
    if (!m_mouse || m_mouse->view != window.id() || !m_mouse->down)
        return;

    m_mouse->down = false;
    send(mouseEvent(kCancel));
    if (m_mouse->left)
        removeMouse();
}

bool PointerInput::isPressed() const
{
    return m_mouse && m_mouse->down;
}

bool PointerInput::isPanning() const
{
    return m_panZoom.has_value();
}

Qt::MouseButton PointerInput::buttonPressedAt(int64_t time) const
{
    const auto it = std::find_if(m_lastPresses.crbegin(), m_lastPresses.crend(), [time](Press press) { return press.time == time; });
    return it == m_lastPresses.crend() ? Qt::LeftButton : it->button;
}

void PointerInput::addMouse(const FlutterWindow &window, QPointF pos)
{
    if (m_mouse && m_mouse->view == window.id()) {
        m_mouse->left = m_mouse->left && m_mouse->down;
        return;
    }

    // If it's still in another view, the engine removes it from there
    m_mouse = Mouse { .view = window.id(), .pos = pos * window.viewPixelRatio() };
    send(mouseEvent(kAdd));
}

void PointerInput::removeMouse()
{
    send(mouseEvent(kRemove));
    m_mouse.reset();
    m_embedder.m_platformViews->mouseLeft();
}

void PointerInput::startPanZoom(const FlutterWindow &window, QPointF pos)
{
    if (m_panZoom && m_panZoom->view == window.id())
        return;

    endPanZoom();
    m_panZoom = PanZoom { .view = window.id(), .pos = pos * window.viewPixelRatio() };
    send(panZoomEvent(kAdd));
    send(panZoomEvent(kPanZoomStart));
}

void PointerInput::updatePanZoom()
{
    send(panZoomEvent(kPanZoomUpdate));
}

void PointerInput::endPanZoom()
{
    if (!m_panZoom)
        return;

    send(panZoomEvent(kPanZoomEnd));
    send(panZoomEvent(kRemove));
    m_panZoom.reset();
}

FlutterPointerEvent PointerInput::mouseEvent(FlutterPointerPhase phase) const
{
    FlutterPointerEvent event = {};
    event.struct_size = sizeof(event);
    event.phase = phase;
    event.timestamp = Embedder::timestamp();
    event.device = s_mouseDevice;
    event.device_kind = kFlutterPointerDeviceKindMouse;
    event.view_id = m_mouse->view;
    event.x = m_mouse->pos.x();
    event.y = m_mouse->pos.y();
    return event;
}

FlutterPointerEvent PointerInput::panZoomEvent(FlutterPointerPhase phase) const
{
    FlutterPointerEvent event = {};
    event.struct_size = sizeof(event);
    event.phase = phase;
    event.timestamp = Embedder::timestamp();
    event.device = s_trackpadDevice;
    event.device_kind = kFlutterPointerDeviceKindTrackpad;
    event.view_id = m_panZoom->view;
    event.x = m_panZoom->pos.x();
    event.y = m_panZoom->pos.y();
    event.pan_x = m_panZoom->pan.x();
    event.pan_y = m_panZoom->pan.y();
    event.scale = m_panZoom->scale;
    event.rotation = m_panZoom->rotation;
    return event;
}

void PointerInput::send(const FlutterPointerEvent &event)
{
    if (m_embedder.engine())
        FlutterEngineSendPointerEvent(m_embedder.engine(), &event, 1);
}
