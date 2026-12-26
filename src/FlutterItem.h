/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include "FlutterWindow.h"
#include "ViewHost.h"

#include <QPointer>
#include <QQuickItem>

namespace KDAB {

/// Shows a Flutter view inside a QtQuick scene, as an item like any other: it can be overlapped, clipped,
/// transformed or translucent.
/// Create the Embedder with Feature::Offscreen. QtQuick has to use OpenGL, and Qt::AA_ShareOpenGLContexts must be set.
///
/// Embedder keeps ownership of the window. Destroying the item removes the view from Flutter,
/// except for the main one, which Flutter can't remove. That one can be put in another item.
class FlutterItem : public QQuickItem, private ViewHost
{
    Q_OBJECT
    Q_PROPERTY(KDAB::FlutterWindow *flutterWindow READ flutterWindow WRITE setFlutterWindow NOTIFY flutterWindowChanged)
public:
    explicit FlutterItem(QQuickItem *parent = nullptr);
    ~FlutterItem() override;

    /// Makes FlutterItem available in QML, with "import KDAB.Flutter"
    static void registerQmlType();

    /// Never shown, it only identifies the view. Set to nullptr if the embedder is destroyed.
    FlutterWindow *flutterWindow() const;
    void setFlutterWindow(FlutterWindow *);

Q_SIGNALS:
    void flutterWindowChanged();

protected:
    bool event(QEvent *) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery) const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange, const ItemChangeData &) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void hoverEnterEvent(QHoverEvent *) override;
    void hoverMoveEvent(QHoverEvent *) override;
    void hoverLeaveEvent(QHoverEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *) override;
    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;

private:
    qreal pixelRatio() const override;
    bool isShown() const override;
    bool isFocused() const override;
    void setViewCursor(Qt::CursorShape) override;
    QtEmbedderWindowPosition mapToNativeWindow(QPointF viewPosition) const override;
    void returnKey(QKeyEvent &) override;
    void viewTaken() override;

    /// Returns false if there's no window to handle it
    bool forward(QEvent *);
    void updateViewSize();
    void handleFocusRequest();
    void handleFocusLeft(bool forward);

    QPointer<FlutterWindow> m_flutterWindow;
    QMetaObject::Connection m_visibilityConnection;
};
}
