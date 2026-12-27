/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QHash>
#include <QMutex>
#include <QSet>
#include <QWindow>

#include <functional>
#include <memory>

#include <embedder.h>

#include "NativeWindow.h"

class QInputMethodEvent;
class QOpenGLContext;

namespace KDAB {
class Embedder;
class OffscreenTarget;
class PointerInput;
class ViewHost;
class FlutterWindow : public QWindow
{
    Q_OBJECT
public:
    ~FlutterWindow() override;

    /// Returns the window id inside Flutter
    /// ids are sequential, the first window has id 0
    FlutterViewId id() const;

Q_SIGNALS:
    /// Tab or backtab was pressed in the last or first Flutter widget. Only happens in routes using
    /// TraversalEdgeBehavior.leaveFlutterView, by default the focus wraps around inside Flutter.
    void focusLeft(bool forward);

    /// Flutter wants the focus, but the window is embedded and the focus is outside Flutter.
    /// Activate the window to accept it.
    void focusRequested();

    /// There's a new frame. Only with Feature::Offscreen.
    void frameReady();

protected:
    bool event(QEvent *ev) override;

    void resizeEvent(QResizeEvent *ev) override;

    void keyPressEvent(QKeyEvent *ev) override;

    void keyReleaseEvent(QKeyEvent *ev) override;

    void mousePressEvent(QMouseEvent *ev) override;

    void mouseReleaseEvent(QMouseEvent *ev) override;

    void mouseDoubleClickEvent(QMouseEvent *) override;

    void mouseMoveEvent(QMouseEvent *ev) override;

    void wheelEvent(QWheelEvent *ev) override;

    void sendKeyEventToFlutter(QKeyEvent *ev);

    void focusInEvent(QFocusEvent *ev) override;

    void focusOutEvent(QFocusEvent *ev) override;

    void closeEvent(QCloseEvent *ev) override;

private:
    friend QtEmbedderWindowPosition(::QtEmbedderMapToNativeWindow)(int64_t, int64_t, double, double);
    friend class Embedder;
    friend class FlutterWidget;
    friend class FlutterItem;
    friend class PointerInput;

    /// Use Embedder::addWindow()
    explicit FlutterWindow(Embedder &);

    /// Returns the OpenGL context
    QOpenGLContext *glContext() const;

    /// Convenience method to make the window's GL context current.
    /// Uses an offscreen surface while the window doesn't have one.
    bool makeCurrent();

    /// Does nothing while the window doesn't have a surface.
    /// Called from the raster thread.
    void swapBuffers();

    /// Where the view is rendered with Feature::Offscreen, nullptr otherwise
    OffscreenTarget *offscreenTarget() const;

    /// These are the host's if the view is offscreen
    qreal viewPixelRatio() const;
    bool isViewShown() const;
    bool isViewFocused() const;
    void setViewCursor(Qt::CursorShape);
    QtEmbedderWindowPosition mapToNativeWindow(QPointF viewPosition) const;

    /// Takes the window back from its container, which would otherwise delete it
    void detach();
    /// Called when its FlutterWidget or FlutterItem is destroyed
    void release();
    void setNextFocusReason(Qt::FocusReason);

    // For the host
    void setHost(ViewHost *);
    void setHostSize(QSize);
    void hostStateChanged();
    void cancelMouse();
    void refuseFocus();
    bool hasSameEmbedder(const FlutterWindow &) const;

    void sendSizeMetrics(QSize);
    void sendViewFocus(FlutterViewFocusState, FlutterViewFocusDirection = kUndefined);

    /// Flutter moved its focus to this window
    void handleFocusRequest(FlutterViewFocusDirection);
    struct PendingInput
    {
        FlutterKeyEventType type = kFlutterKeyEventTypeDown;
        quint64 physical = 0;
        quint64 logical = 0;
        size_t timestamp = 0;
        bool synthesized = false;
        int qtKey = 0;
        Qt::KeyboardModifiers modifiers;
        QString text;
        QByteArray rawMessage; // For the legacy flutter/keyevent channel
        std::shared_ptr<QKeyEvent> qtEvent; // Not set if synthesized
        bool overrodeShortcut = false;

        std::shared_ptr<QInputMethodEvent> inputMethodEvent; // If set, it's not a key
    };

    void enqueueInput(const PendingInput &);
    void sendInput(const PendingInput &);
    void enqueuePointerInput(std::function<void(PointerInput &)> send);
    void enqueueMouseEvent(const QMouseEvent &);
    void onKeyReply(const PendingInput &, bool handled);
    /// Gives Qt a key that Flutter didn't use
    void returnKey(const PendingInput &);
    Embedder &m_embedder;
    const FlutterViewId m_id;
    std::unique_ptr<OffscreenTarget> m_offscreenTarget;
    ViewHost *m_host = nullptr;
    bool m_closed = false;
    QMutex m_surfaceMutex; // The raster thread can be using the surface when Qt destroys it
    bool m_hasSurface = false;
    bool m_canSwap = false; // Whether the frame started on the current surface
    QHash<quint64, quint64> m_pressedKeys; // physical to logical
    QSet<quint64> m_returnedKeys; // physical, the ones whose press went to the parent
    bool m_overrodeShortcut = false;
    Qt::FocusReason m_nextFocusReason = Qt::NoFocusReason;
};
}
