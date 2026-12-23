/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QHash>
#include <QWindow>

#include <embedder.h>

class QOpenGLContext;

namespace KDAB {
class Embedder;
class FlutterWindow : public QWindow
{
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
    void resizeEvent(QResizeEvent *ev) override;

    void keyPressEvent(QKeyEvent *ev) override;

    void keyReleaseEvent(QKeyEvent *ev) override;

    void mousePressEvent(QMouseEvent *ev) override;

    void mouseReleaseEvent(QMouseEvent *ev) override;

    void mouseDoubleClickEvent(QMouseEvent *) override;

    void mouseMoveEvent(QMouseEvent *ev) override;

    void sendMouseEventToFlutter(QMouseEvent *ev);
    void sendKeyEventToFlutter(QKeyEvent *ev);

    void focusOutEvent(QFocusEvent *ev) override;

    void closeEvent(QCloseEvent *ev) override;

private:
    friend class Embedder;
    void sendSizeMetrics(QSize);
    void sendRawKeyEventToFlutter(QKeyEvent *ev, quint64 logical);
    Embedder &m_embedder;
    const FlutterViewId m_id;
    bool m_closed = false;
    bool m_pointerDown = false;
    QHash<quint64, quint64> m_pressedKeys; // physical to logical
};
}
