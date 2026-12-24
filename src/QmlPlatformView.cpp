/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "QmlPlatformView.h"
#include "Embedder.h"
#include "ExternalTexture.h"

#include <flutter/standard_message_codec.h>

#include <QCoreApplication>
#include <QGuiApplication>
#include <QLineF>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTouchEvent>
#include <QVariantMap>
#include <QtMath>

#include <private/qeventpoint_p.h>
#include <private/qpointingdevice_p.h>
#include <rhi/qrhi.h>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

using namespace KDAB;

static QVariant toVariant(const flutter::EncodableValue &value)
{
    return std::visit([]<typename T>(const T &v) -> QVariant {
        if constexpr (std::is_same_v<T, std::monostate> || std::is_same_v<T, flutter::CustomEncodableValue>) {
            return {};
        } else if constexpr (std::is_same_v<T, std::string>) {
            return QString::fromStdString(v);
        } else if constexpr (std::is_same_v<T, flutter::EncodableList>) {
            QVariantList list;
            for (const auto &element : v)
                list << toVariant(element);
            return list;
        } else if constexpr (std::is_same_v<T, flutter::EncodableMap>) {
            QVariantMap map;
            for (const auto &[key, element] : v)
                map.insert(toVariant(key).toString(), toVariant(element));
            return map;
        } else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
            return QByteArray(reinterpret_cast<const char *>(v.data()), qsizetype(v.size()));
        } else if constexpr (std::is_arithmetic_v<T>) {
            if constexpr (std::is_same_v<T, int64_t>)
                return qint64(v);
            else
                return v;
        } else { // The other typed lists
            QVariantList list;
            for (const auto element : v) {
                if constexpr (std::is_same_v<T, std::vector<int64_t>>)
                    list << qint64(element);
                else
                    list << element;
            }
            return list;
        }
    },
                      static_cast<const flutter::EncodableValue::super &>(value));
}

/// Renders a QML scene to textures
class QmlPlatformView::Scene : public QObject
{
public:
    Scene(Embedder &embedder, QSizeF size, qreal pixelRatio)
        : m_window(&m_control)
        , m_texture(std::make_unique<ExternalTexture>(embedder))
        , m_size(size)
        , m_pixelRatio(pixelRatio)
        // Its own, as grabs are kept in the device, and the item showing Flutter can have the grab of the real one
        , m_mouse("Flutter mouse", 0, QInputDevice::DeviceType::Mouse, QPointingDevice::PointerType::Generic,
                  QInputDevice::Capability::Position, 1, 5)
        , m_touchScreen("Flutter touch screen", 0, QInputDevice::DeviceType::TouchScreen, QPointingDevice::PointerType::Finger,
                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 10, 0)
    {
        m_window.setColor(Qt::transparent);
        connect(&m_control, &QQuickRenderControl::sceneChanged, this, &Scene::scheduleRender);
        connect(&m_control, &QQuickRenderControl::renderRequested, this, &Scene::scheduleRender);

        m_texture->setFrameShownCallback([this] {
            QMetaObject::invokeMethod(this, [this] {
                m_waitingForFlutter = false;
                if (m_needsRender)
                    scheduleRender();
            }, Qt::QueuedConnection);
        });
    }

    bool init(std::unique_ptr<QQuickItem> root)
    {
        if (!m_control.initialize())
            return false;

        m_root = std::move(root);
        m_root->setParentItem(m_window.contentItem());
        resize(m_size, m_pixelRatio);
        return true;
    }

    /// Deletes itself when Flutter doesn't need the textures anymore
    void release()
    {
        m_root.reset();
        m_texture.reset();
        // The engine might be gone already, and nothing processes events when quitting
        QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
        m_released = true;
        if (m_usedBuffers == 0)
            delete this;
    }

    int64_t textureId() const
    {
        return m_texture->id();
    }

    void resize(QSizeF size, qreal pixelRatio)
    {
        m_size = size;
        m_pixelRatio = pixelRatio;
        // There's no resize event without a platform window
        m_window.setGeometry(QRect({}, QSize(qCeil(size.width()), qCeil(size.height()))));
        m_window.contentItem()->setSize(size);
        m_root->setSize(size);
        render();
    }

    void handleMouse(const PlatformViewInput &input)
    {
        const auto &point = input.points.first();
        if (input.isCanceled) {
            QMouseEvent ev(QEvent::MouseMove, point.pos, point.pos, Qt::NoButton, Qt::NoButton, {}, &m_mouse);
            ungrab(ev, ev.point(0));
            m_lastPress.reset();
            return;
        }

        const bool isPress = point.state == QEventPoint::State::Pressed;
        const bool isRelease = point.state == QEventPoint::State::Released;
        sendMouse(isPress         ? QEvent::MouseButtonPress
                      : isRelease ? QEvent::MouseButtonRelease
                                  : QEvent::MouseMove,
                  input);

        if (!isPress)
            return;

        // Qt sends it in addition to the press
        const auto hints = QGuiApplication::styleHints();
        const bool isDoubleClick = m_lastPress && m_lastPress->mouseButton == input.mouseButton
            && input.timestamp - m_lastPress->timestamp < ulong(hints->mouseDoubleClickInterval())
            && QLineF(m_lastPress->points.first().pos, point.pos).length() <= hints->mouseDoubleClickDistance();
        if (isDoubleClick) {
            sendMouse(QEvent::MouseButtonDblClick, input);
            m_lastPress.reset();
        } else {
            m_lastPress = input;
        }
    }

    void handleTouch(const PlatformViewInput &input)
    {
        auto device = QPointingDevicePrivate::get(&m_touchScreen);
        if (input.isCanceled) {
            QTouchEvent ev(QEvent::TouchCancel, &m_touchScreen);
            ev.setTimestamp(input.timestamp);
            QCoreApplication::sendEvent(&m_window, &ev);
            device->activePoints.clear();
            return;
        }

        // What QGuiApplication does for the touches of the window system
        QList<QEventPoint> points;
        QEventPoint::States states;
        for (const auto &point : input.points) {
            if (point.state != QEventPoint::State::Pressed && !device->queryPointById(point.id))
                continue;

            QEventPoint update(point.id, point.state, point.pos, point.pos);
            QMutableEventPoint::setPressure(update, point.pressure);

            QEventPoint &persistent = device->pointById(point.id)->eventPoint;
            persistent.setAccepted(false);
            QMutableEventPoint::update(update, persistent);
            QMutableEventPoint::setScenePosition(persistent, point.pos);
            QMutableEventPoint::setPosition(persistent, point.pos);
            QMutableEventPoint::setTimestamp(persistent, input.timestamp);
            points << persistent;
            states |= point.state;
        }
        if (points.isEmpty())
            return;

        QTouchEvent ev(states == QEventPoint::State::Pressed        ? QEvent::TouchBegin
                           : states == QEventPoint::State::Released ? QEvent::TouchEnd
                                                                    : QEvent::TouchUpdate,
                       &m_touchScreen, {}, points);
        ev.QInputEvent::setTimestamp(input.timestamp);
        QCoreApplication::sendEvent(&m_window, &ev);

        for (const auto &point : std::as_const(points)) {
            if (point.state() == QEventPoint::State::Released) {
                ungrab(ev, point);
                device->removePointById(point.id());
            }
        }
    }

private:
    struct Buffer
    {
        std::unique_ptr<QRhiTexture> texture;
        std::unique_ptr<QRhiRenderBuffer> depthStencil;
        std::unique_ptr<QRhiTextureRenderTarget> target;
        std::unique_ptr<QRhiRenderPassDescriptor> renderPass;
        bool isUsed = false; // By Flutter
    };

    static void ungrab(QPointerEvent &ev, const QEventPoint &point)
    {
        ev.setExclusiveGrabber(point, nullptr);
        ev.clearPassiveGrabbers(point);
    }

    void sendMouse(QEvent::Type type, const PlatformViewInput &input)
    {
        const QPointF pos = input.points.first().pos;
        const bool isMove = type == QEvent::MouseMove;
        const bool isRelease = type == QEvent::MouseButtonRelease;
        QMouseEvent ev(type, pos, pos, isMove ? Qt::NoButton : input.mouseButton,
                       isRelease ? Qt::NoButton : input.mouseButton, {}, &m_mouse);
        ev.setTimestamp(input.timestamp);
        QCoreApplication::sendEvent(&m_window, &ev);
        if (isRelease)
            ungrab(ev, ev.point(0));
    }

    void scheduleRender()
    {
        m_needsRender = true;
        if (m_waitingForFlutter || std::exchange(m_renderScheduled, true))
            return;

        QMetaObject::invokeMethod(this, [this] {
            m_renderScheduled = false;
            if (m_needsRender && !m_waitingForFlutter && m_root)
                render();
        }, Qt::QueuedConnection);
    }

    void render()
    {
        const QSize pixelSize(qMax(1, qRound(m_size.width() * m_pixelRatio)), qMax(1, qRound(m_size.height() * m_pixelRatio)));
        Buffer *buffer = unusedBuffer(pixelSize);
        if (!buffer)
            return;

        auto target = QQuickRenderTarget::fromRhiRenderTarget(buffer->target.get());
        target.setDevicePixelRatio(m_pixelRatio);
        target.setMirrorVertically(true); // Flutter shows the first row at the top
        m_window.setRenderTarget(target);

        m_needsRender = false;
        m_control.polishItems();
        m_control.beginFrame();
        m_control.sync();
        m_control.render();
        m_control.endFrame();

        buffer->isUsed = true;
        ++m_usedBuffers;
        m_waitingForFlutter = true;
        m_control.rhi()->makeThreadLocalNativeContextCurrent();
        m_texture->setTexture(GLuint(buffer->texture->nativeTexture().object), pixelSize, [this, buffer] {
            QMetaObject::invokeMethod(this, [this, buffer] {
                buffer->isUsed = false;
                --m_usedBuffers;
                if (m_released && m_usedBuffers == 0)
                    deleteLater();
            }, Qt::QueuedConnection);
        });
    }

    Buffer *unusedBuffer(QSize size)
    {
        std::erase_if(m_buffers, [size](const auto &buffer) {
            return !buffer->isUsed && buffer->texture->pixelSize() != size;
        });

        const auto it = std::find_if(m_buffers.cbegin(), m_buffers.cend(), [](const auto &buffer) { return !buffer->isUsed; });
        if (it != m_buffers.cend())
            return it->get();

        QRhi *rhi = m_control.rhi();
        auto buffer = std::make_unique<Buffer>();
        buffer->texture.reset(rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
        buffer->depthStencil.reset(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size));
        if (!buffer->texture->create() || !buffer->depthStencil->create()) {
            qWarning() << "QmlPlatformView: Could not create a texture with size" << size;
            return nullptr;
        }

        QRhiTextureRenderTargetDescription description { QRhiColorAttachment(buffer->texture.get()) };
        description.setDepthStencilBuffer(buffer->depthStencil.get());
        buffer->target.reset(rhi->newTextureRenderTarget(description));
        buffer->renderPass.reset(buffer->target->newCompatibleRenderPassDescriptor());
        buffer->target->setRenderPassDescriptor(buffer->renderPass.get());
        if (!buffer->target->create()) {
            qWarning("QmlPlatformView: Could not create a render target");
            return nullptr;
        }

        m_buffers.push_back(std::move(buffer));
        return m_buffers.back().get();
    }

    // The buffers must be destroyed before the control, which has the GL context
    QQuickRenderControl m_control;
    QQuickWindow m_window;
    std::vector<std::unique_ptr<Buffer>> m_buffers;
    std::unique_ptr<ExternalTexture> m_texture;
    std::unique_ptr<QQuickItem> m_root;
    QSizeF m_size;
    qreal m_pixelRatio;
    QPointingDevice m_mouse;
    QPointingDevice m_touchScreen;
    std::optional<PlatformViewInput> m_lastPress;
    int m_usedBuffers = 0;
    bool m_released = false;
    bool m_needsRender = false;
    bool m_renderScheduled = false;
    bool m_waitingForFlutter = false; // The last frame wasn't shown yet, so a new one would be wasted
};

void QmlPlatformView::registerType(Embedder &embedder, const std::string &viewType, const QUrl &url, QQmlEngine *engine)
{
    const auto ownEngine = engine ? nullptr : std::make_shared<QQmlEngine>();
    embedder.registerViewType(viewType, [url, engine, ownEngine](Embedder &embedder, const Args &args) {
        return create(embedder, args, url, engine ? *engine : *ownEngine);
    });
}

std::unique_ptr<PlatformView> QmlPlatformView::create(Embedder &embedder, const Args &args, const QUrl &url, QQmlEngine &engine)
{
    QVariantMap properties;
    if (!args.creationParams.isEmpty()) {
        const auto params = flutter::StandardMessageCodec::GetInstance().DecodeMessage(
            reinterpret_cast<const uint8_t *>(args.creationParams.constData()), size_t(args.creationParams.size()));
        if (params)
            properties = toVariant(*params).toMap();
    }

    QQmlComponent component(&engine, url);
    std::unique_ptr<QObject> object(component.isReady() ? component.createWithInitialProperties(properties) : nullptr);
    if (!object) {
        qWarning().noquote() << "QmlPlatformView: Could not load" << url.toString() << component.errorString();
        return nullptr;
    }

    auto item = qobject_cast<QQuickItem *>(object.get());
    if (!item) {
        qWarning().noquote() << "QmlPlatformView: The root isn't an Item in" << url.toString();
        return nullptr;
    }
    object.release();

    auto scene = std::make_unique<Scene>(embedder, args.size, args.pixelRatio);
    if (!scene->init(std::unique_ptr<QQuickItem>(item))) {
        qWarning("QmlPlatformView: Could not initialize QtQuick, it needs OpenGL");
        return nullptr;
    }
    return std::unique_ptr<PlatformView>(new QmlPlatformView(scene.release()));
}

QmlPlatformView::QmlPlatformView(Scene *scene)
    : m_scene(scene)
{
}

QmlPlatformView::~QmlPlatformView()
{
    m_scene->release();
}

int64_t QmlPlatformView::textureId() const
{
    return m_scene->textureId();
}

void QmlPlatformView::resize(QSizeF size, qreal pixelRatio)
{
    m_scene->resize(size, pixelRatio);
}

void QmlPlatformView::handleInput(const PlatformViewInput &input)
{
    if (input.mouseButton == Qt::NoButton)
        m_scene->handleTouch(input);
    else
        m_scene->handleMouse(input);
}
