/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QHash>
#include <QQueue>
#include <QWindow>

#include <memory>

#include <embedder.h>

class QInputMethodEvent;
class QOpenGLContext;

namespace KDAB {
class Embedder;
class FlutterWindow : public QWindow
{
    Q_OBJECT
public:
    explicit FlutterWindow(Embedder &);

    /// Returns the window id inside Flutter
    /// ids are sequential, the first window has id 0
    FlutterViewId id() const;

    /// Returns the OpenGL context
    QOpenGLContext *glContext() const;

    /// Convenience method to make the window's GL context current
    bool makeCurrent();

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
    friend class Embedder;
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

        std::shared_ptr<QInputMethodEvent> inputMethodEvent; // If set, it's not a key
    };

    void enqueueInput(const PendingInput &);
    void sendPendingInput();
    void onKeyReply(const PendingInput &, bool handled);
    Embedder &m_embedder;
    const FlutterViewId m_id;
    bool m_closed = false;
    QHash<quint64, quint64> m_pressedKeys; // physical to logical
    QQueue<PendingInput> m_pendingInput;
    bool m_waitingForKeyReply = false;
};
}
