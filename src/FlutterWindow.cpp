/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "FlutterWindow.h"
#include "Embedder.h"

#include <QDebug>
#include <QMouseEvent>
#include <QOpenGLContext>

using namespace KDAB;

static FlutterViewId s_nextId = 0;

FlutterWindow::FlutterWindow(Embedder &embedder)
    : m_embedder(embedder)
    , m_id(s_nextId++)
{
    setFormat(embedder.surfaceFormat());
    setSurfaceType(QWindow::OpenGLSurface);
}

void FlutterWindow::resizeEvent(QResizeEvent *ev)
{
    const qreal pixelRatio = devicePixelRatio();

    FlutterWindowMetricsEvent event = {};
    event.struct_size = sizeof(event);

    sendSizeMetrics(ev->size());

    return QWindow::resizeEvent(ev);
}

void FlutterWindow::sendSizeMetrics(QSize sz)
{
    if (!m_embedder.engine())
        // No engine yet
        return;

    const qreal pixelRatio = devicePixelRatio();

    FlutterWindowMetricsEvent event = {};
    event.struct_size = sizeof(event);

    // Flutter needs to know in physical pixels
    event.width = size_t(sz.width() * pixelRatio);
    event.height = size_t(sz.height() * pixelRatio);
    event.view_id = m_id;

    event.pixel_ratio = pixelRatio;
    FlutterEngineResult result = FlutterEngineSendWindowMetricsEvent(m_embedder.engine(), &event);
    if (result != kSuccess) {
        qWarning() << "FlutterWindow::resizeEvent: Failed to send window metrics event:" << result << "Engine:" << m_embedder.engine()
                   << "Event width:" << event.width << "height:" << event.height;
    }
}

void FlutterWindow::keyPressEvent(QKeyEvent *ev)
{
    sendKeyEventToFlutter(ev, FlutterKeyEventType::kFlutterKeyEventTypeDown);
}

void FlutterWindow::keyReleaseEvent(QKeyEvent *ev)
{
    sendKeyEventToFlutter(ev, FlutterKeyEventType::kFlutterKeyEventTypeUp);
}

void FlutterWindow::mousePressEvent(QMouseEvent *ev)
{
    sendMouseEventToFlutter(ev);
}

void FlutterWindow::mouseReleaseEvent(QMouseEvent *ev)
{
    sendMouseEventToFlutter(ev);
}

void FlutterWindow::mouseDoubleClickEvent(QMouseEvent *)
{
    // Qt already sent a press for it, a second one would abort the engine
}

void FlutterWindow::mouseMoveEvent(QMouseEvent *ev)
{
}

void FlutterWindow::sendMouseEventToFlutter(QMouseEvent *ev)
{
    const bool wasDown = m_pointerDown;
    m_pointerDown = ev->buttons() != Qt::NoButton;
    if (!wasDown && !m_pointerDown)
        return;

    FlutterPointerEvent event = {};
    event.struct_size = sizeof(event);

    // The engine aborts on kDown if already down. Only the first press and the last release change phase.
    if (wasDown && m_pointerDown)
        event.phase = FlutterPointerPhase::kMove;
    else
        event.phase = m_pointerDown ? FlutterPointerPhase::kDown : FlutterPointerPhase::kUp;

    // Both use the same bits
    static_assert(int(Qt::LeftButton) == kFlutterPointerButtonMousePrimary);
    static_assert(int(Qt::RightButton) == kFlutterPointerButtonMouseSecondary);
    static_assert(int(Qt::MiddleButton) == kFlutterPointerButtonMouseMiddle);
    static_assert(int(Qt::BackButton) == kFlutterPointerButtonMouseBack);
    static_assert(int(Qt::ForwardButton) == kFlutterPointerButtonMouseForward);
    event.device_kind = kFlutterPointerDeviceKindMouse;
    event.buttons = ev->buttons().toInt();

    // flutter needs the event in physical pixels
    const QPoint pos = ev->pos();
    event.x = pos.x() * devicePixelRatio();
    event.y = pos.y() * devicePixelRatio();

    event.view_id = m_id;

    // In microseconds, while the engine clock is in nanoseconds
    event.timestamp = size_t(FlutterEngineGetCurrentTime() / 1000);
    FlutterEngineSendPointerEvent(m_embedder.engine(), &event, 1);
}

void FlutterWindow::sendKeyEventToFlutter(QKeyEvent *ev, FlutterKeyEventType type)
{
    FlutterKeyEvent event;
    FlutterKeyEventCallback callback = [](bool handled, void *userdata) { };
    event.struct_size = sizeof(event);
    event.synthesized = false;
    event.timestamp = ev->timestamp();
    event.type = type;
    event.device_type = kFlutterKeyEventDeviceTypeKeyboard;
    std::string text = ev->text().toStdString();
    event.character = text.c_str();
    event.logical = ev->key();
    event.physical = ev->nativeScanCode();

    FlutterEngineSendKeyEvent(m_embedder.engine(), &event,
                              callback, nullptr);
}

void FlutterWindow::closeEvent(QCloseEvent *ev)
{
    ev->setAccepted(m_embedder.closeWindow(*this));
}

FlutterViewId FlutterWindow::id() const
{
    return m_id;
}

QOpenGLContext *FlutterWindow::glContext() const
{
    return m_embedder.glContext();
}

bool FlutterWindow::makeCurrent()
{
    return glContext()->makeCurrent(this);
}
