/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "FlutterItem.h"
#include "OffscreenTarget.h"
#include "ViewHost.h"

#include <QCursor>
#include <QKeyEvent>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QtQml>

using namespace KDAB;

namespace {
struct FrameNode : public QSGSimpleTextureNode
{
    FrameNode()
    {
        setOwnsTexture(true);
        setFiltering(QSGTexture::Linear);
        setTextureCoordinatesTransform(QSGSimpleTextureNode::MirrorVertically);
    }

    std::shared_ptr<OffscreenTarget::Frame> frame;
};
}

struct FlutterItem::Host : public ViewHost
{
    explicit Host(FlutterItem &item)
        : item(item)
    {
    }

    qreal pixelRatio() const override
    {
        return item.window() ? item.window()->effectiveDevicePixelRatio() : qGuiApp->devicePixelRatio();
    }

    bool isShown() const override
    {
        const auto window = item.window();
        return item.isVisible() && window && window->visibility() != QWindow::Hidden && window->visibility() != QWindow::Minimized;
    }

    bool isFocused() const override
    {
        return item.hasActiveFocus();
    }

    void setViewCursor(Qt::CursorShape shape) override
    {
        item.setCursor(shape);
    }

    QtEmbedderWindowPosition mapToNativeWindow(QPointF viewPosition) const override
    {
        const qreal ratio = pixelRatio();
        const QPointF pos = item.mapToScene(viewPosition / ratio) * ratio;
        return { int64_t(item.window()->winId()), pos.x(), pos.y() };
    }

    void returnKey(QKeyEvent &ev) override
    {
        for (QQuickItem *parent = item.parentItem(); parent; parent = parent->parentItem()) {
            ev.accept();
            QCoreApplication::sendEvent(parent, &ev);
            if (ev.isAccepted())
                return;
        }
    }

    void viewTaken() override
    {
        item.m_flutterWindow->disconnect(&item);
        item.m_flutterWindow = nullptr;
        item.update();
        Q_EMIT item.flutterWindowChanged();
    }

    FlutterItem &item;
};

FlutterItem::FlutterItem(QQuickItem *parent)
    : QQuickItem(parent)
    , m_host(std::make_unique<Host>(*this))
{
    setFlag(ItemHasContents);
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
}

FlutterItem::~FlutterItem()
{
    if (m_flutterWindow) {
        m_flutterWindow->disconnect(this);
        m_flutterWindow->setHost(nullptr);
        m_flutterWindow->release();
    }
}

void FlutterItem::registerQmlType()
{
    qmlRegisterType<FlutterItem>("KDAB.Flutter", 1, 0, "FlutterItem");
}

FlutterWindow *FlutterItem::flutterWindow() const
{
    return m_flutterWindow;
}

void FlutterItem::setFlutterWindow(FlutterWindow *flutterWindow)
{
    if (m_flutterWindow == flutterWindow)
        return;

    if (flutterWindow && !flutterWindow->offscreenTarget()) {
        qWarning("FlutterItem: the Embedder needs Feature::Offscreen");
        return;
    }

    if (m_flutterWindow) {
        m_flutterWindow->disconnect(this);
        m_flutterWindow->setHost(nullptr);
    }

    m_flutterWindow = flutterWindow;
    if (flutterWindow) {
        flutterWindow->setHost(m_host.get());
        connect(flutterWindow, &FlutterWindow::frameReady, this, &QQuickItem::update);
        connect(flutterWindow, &FlutterWindow::focusRequested, this, &FlutterItem::handleFocusRequest);
        connect(flutterWindow, &FlutterWindow::focusLeft, this, &FlutterItem::handleFocusLeft);
        connect(flutterWindow, &QObject::destroyed, this, [this] {
            update();
            Q_EMIT flutterWindowChanged();
        });
        updateViewSize();
        if (hasActiveFocus()) {
            QFocusEvent ev(QEvent::FocusIn);
            forward(&ev);
        }
    }

    update();
    Q_EMIT flutterWindowChanged();
}

bool FlutterItem::forward(QEvent *ev)
{
    return m_flutterWindow && m_flutterWindow->event(ev);
}

bool FlutterItem::event(QEvent *ev)
{
    switch (ev->type()) {
    case QEvent::ShortcutOverride:
        QQuickItem::event(ev);
        if (!ev->isAccepted())
            forward(ev);
        return true;
    case QEvent::InputMethod:
        return forward(ev);
    case QEvent::FocusIn:
    case QEvent::FocusOut:
        forward(ev);
        if (m_flutterWindow)
            m_flutterWindow->hostStateChanged();
        break;
    default:
        break;
    }

    return QQuickItem::event(ev);
}

QVariant FlutterItem::inputMethodQuery(Qt::InputMethodQuery query) const
{
    QInputMethodQueryEvent ev(query);
    if (m_flutterWindow)
        m_flutterWindow->event(&ev);
    return ev.value(query);
}

void FlutterItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        updateViewSize();
        update();
    }
}

void FlutterItem::itemChange(ItemChange change, const ItemChangeData &data)
{
    switch (change) {
    case ItemSceneChange:
        disconnect(m_visibilityConnection);
        if (data.window) {
            m_visibilityConnection = connect(data.window, &QWindow::visibilityChanged, this, [this] {
                if (m_flutterWindow)
                    m_flutterWindow->hostStateChanged();
            });
        }
        [[fallthrough]];
    case ItemDevicePixelRatioHasChanged:
        updateViewSize();
        [[fallthrough]];
    case ItemVisibleHasChanged:
        if (m_flutterWindow)
            m_flutterWindow->hostStateChanged();
        break;
    default:
        break;
    }

    QQuickItem::itemChange(change, data);
}

void FlutterItem::updateViewSize()
{
    const QSize newSize(qCeil(width()), qCeil(height()));
    if (m_flutterWindow && !newSize.isEmpty())
        m_flutterWindow->setHostSize(newSize);
}

void FlutterItem::keyPressEvent(QKeyEvent *ev)
{
    ev->setAccepted(forward(ev));
}

void FlutterItem::keyReleaseEvent(QKeyEvent *ev)
{
    ev->setAccepted(forward(ev));
}

void FlutterItem::hoverEnterEvent(QHoverEvent *ev)
{
    QEnterEvent enter(ev->position(), ev->scenePosition(), ev->globalPosition());
    forward(&enter);
}

void FlutterItem::hoverMoveEvent(QHoverEvent *ev)
{
    QMouseEvent move(QEvent::MouseMove, ev->position(), ev->scenePosition(), ev->globalPosition(), Qt::NoButton,
                     Qt::NoButton, ev->modifiers());
    forward(&move);
}

void FlutterItem::hoverLeaveEvent(QHoverEvent *)
{
    QEvent leave(QEvent::Leave);
    forward(&leave);
}

void FlutterItem::mousePressEvent(QMouseEvent *ev)
{
    // Flutter's drags and lists would lose the mouse to a surrounding Flickable
    setKeepMouseGrab(true);
    forceActiveFocus(Qt::MouseFocusReason);
    forward(ev);
    ev->accept();
}

void FlutterItem::mouseMoveEvent(QMouseEvent *ev)
{
    forward(ev);
    ev->accept();
}

void FlutterItem::mouseReleaseEvent(QMouseEvent *ev)
{
    forward(ev);
    ev->accept();
    if (ev->buttons() == Qt::NoButton)
        setKeepMouseGrab(false);
}

void FlutterItem::mouseDoubleClickEvent(QMouseEvent *ev)
{
    ev->accept();
}

void FlutterItem::mouseUngrabEvent()
{
    setKeepMouseGrab(false);
    if (m_flutterWindow)
        m_flutterWindow->cancelMouse();
}

void FlutterItem::wheelEvent(QWheelEvent *ev)
{
    forward(ev);
    ev->accept();
}

QSGNode *FlutterItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto node = static_cast<FrameNode *>(oldNode);
    const auto api = window()->rendererInterface()->graphicsApi();
    if (api != QSGRendererInterface::OpenGL) {
        qWarning("FlutterItem: QtQuick isn't using OpenGL, call QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)");
        delete node;
        return nullptr;
    }

    const auto frame = m_flutterWindow ? m_flutterWindow->offscreenTarget()->latestFrame() : nullptr;
    if (!frame) {
        delete node;
        return nullptr;
    }

    if (!node)
        node = new FrameNode();

    if (node->frame != frame) {
        node->setTexture(QNativeInterface::QSGOpenGLTexture::fromNative(frame->texture(), window(), frame->size,
                                                                        QQuickWindow::TextureHasAlphaChannel));
        node->frame = frame;
    }

    // The frame can still have the previous size. Not scaling it, as text would look distorted while resizing.
    node->setRect(QRectF(QPointF(), QSizeF(frame->size) / m_host->pixelRatio()));
    return node;
}

void FlutterItem::handleFocusRequest()
{
    if (!window())
        return;

    // Not activeFocusItem(), it's null while the window isn't active
    QQuickItem *focused = window()->contentItem();
    while (focused->isFocusScope() && focused->scopedFocusItem())
        focused = focused->scopedFocusItem();

    const auto other = qobject_cast<FlutterItem *>(focused);
    const bool isSameApp = other && other->m_flutterWindow && other->m_flutterWindow->hasSameEmbedder(*m_flutterWindow);
    if (focused->isFocusScope() || focused == this || isSameApp)
        forceActiveFocus();
    else
        m_flutterWindow->refuseFocus();
}

void FlutterItem::handleFocusLeft(bool forward)
{
    QQuickItem *next = nextItemInFocusChain(forward);
    if (next && next != this)
        next->forceActiveFocus(forward ? Qt::TabFocusReason : Qt::BacktabFocusReason);
}
