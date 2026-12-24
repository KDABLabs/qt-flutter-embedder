/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "FlutterWindow.h"
#include "Embedder.h"
#include "OffscreenTarget.h"
#include "PlatformViews.h"
#include "PointerInput.h"
#include "TextInput.h"
#include "ViewHost.h"
#include "3rdparty/flutter/key_mapping.h"
#include "binary_messenger_impl.h"

#include <QDebug>
#include <QInputMethodEvent>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QPointer>

#include <private/qguiapplication_p.h>
#include <private/qinputcontrol_p.h>

#include <utility>

using namespace KDAB;

// Flutter has a range of key ids for each platform, these are for keys missing from its tables
static constexpr quint64 s_gtkPlane = 0x1500000000;
static constexpr quint64 s_qtPlane = 0x1900000000; // Not used by Flutter

static quint64 physicalKey(QKeyEvent *ev)
{
    // Not set by QTest or virtual keyboards
    const quint32 scanCode = ev->nativeScanCode();
    if (!scanCode)
        return ev->key() ? s_qtPlane | quint32(ev->key()) : 0;

    const auto it = xkb_to_physical_key_map.find(scanCode);
    return it == xkb_to_physical_key_map.cend() ? s_gtkPlane | scanCode : it->second;
}

static quint64 logicalKey(QKeyEvent *ev)
{
    const quint32 keysym = ev->nativeVirtualKey();
    const auto it = gtk_keyval_to_logical_key_map.find(keysym);
    if (it != gtk_keyval_to_logical_key_map.cend())
        return it->second;

    // Below 256, both keysyms and Qt keys are Latin-1
    const quint32 key = keysym ? keysym : quint32(ev->key());
    if (key < 256)
        return QChar::toLower(key);

    return (keysym ? s_gtkPlane : s_qtPlane) | key;
}

/// The message for the legacy flutter/keyevent channel
static QByteArray rawKeyMessage(QKeyEvent *ev, quint64 logical)
{
    int modifiers = 0; // GDK's bits, as the toolkit is gtk
    if (ev->modifiers() & Qt::ShiftModifier)
        modifiers |= 1 << 0;
    if (ev->modifiers() & Qt::ControlModifier)
        modifiers |= 1 << 2;
    if (ev->modifiers() & Qt::AltModifier)
        modifiers |= 1 << 3;
    if (ev->modifiers() & Qt::MetaModifier)
        modifiers |= 1 << 26;

    const auto ucs4 = ev->text().toUcs4();
    return QJsonDocument(QJsonObject {
                             { "type", ev->type() == QEvent::KeyPress ? "keydown" : "keyup" },
                             { "keymap", "linux" },
                             { "toolkit", "gtk" },
                             { "scanCode", qint64(ev->nativeScanCode()) },
                             { "keyCode", qint64(ev->nativeVirtualKey()) },
                             { "modifiers", modifiers },
                             { "unicodeScalarValues", ucs4.isEmpty() ? 0 : qint64(ucs4.first()) },
                             { "specifiedLogicalKey", qint64(logical) },
                         })
        .toJson(QJsonDocument::Compact);
}

FlutterWindow::FlutterWindow(Embedder &embedder)
    : m_embedder(embedder)
    , m_id(embedder.m_nextWindowId++)
{
    setFormat(embedder.surfaceFormat());
    setSurfaceType(QWindow::OpenGLSurface);
    if (embedder.isOffscreen())
        m_offscreenTarget = std::make_unique<OffscreenTarget>();
    connect(this, &QWindow::visibilityChanged, this, [this] {
        m_embedder.updateLifecycleState();
    });
}

FlutterWindow::~FlutterWindow()
{
    detach();
    if (m_offscreenTarget)
        m_embedder.destroyOffscreenTarget(std::move(m_offscreenTarget));
}

OffscreenTarget *FlutterWindow::offscreenTarget() const
{
    return m_offscreenTarget.get();
}

qreal FlutterWindow::viewPixelRatio() const
{
    return m_host ? m_host->pixelRatio() : devicePixelRatio();
}

bool FlutterWindow::isViewShown() const
{
    if (m_offscreenTarget)
        return m_host && m_host->isShown();
    return visibility() != QWindow::Hidden && visibility() != QWindow::Minimized;
}

bool FlutterWindow::isViewFocused() const
{
    if (m_offscreenTarget)
        return m_host && m_host->isFocused();
    return QGuiApplication::focusWindow() == this;
}

void FlutterWindow::setViewCursor(const QCursor &cursor)
{
    if (m_host)
        m_host->setViewCursor(cursor);
    else
        setCursor(cursor);
}

void FlutterWindow::setHost(ViewHost *host)
{
    if (m_host) {
        QEvent leave(QEvent::Leave);
        cancelMouse();
        event(&leave);
        if (m_host->isFocused()) {
            QFocusEvent focusOut(QEvent::FocusOut);
            event(&focusOut);
        }
        if (host)
            m_host->viewTaken();
    }

    m_host = host;
    hostStateChanged();
}

void FlutterWindow::setHostSize(QSize size)
{
    resize(size); // Has no platform window, so there's no resize event
    sendSizeMetrics(size);
}

void FlutterWindow::hostStateChanged()
{
    // Queued, as neither is focused while the focus moves between two hosts
    QMetaObject::invokeMethod(this, [this] { m_embedder.updateLifecycleState(); }, Qt::QueuedConnection);
}

void FlutterWindow::cancelMouse()
{
    m_embedder.m_pointerInput->cancelMouse(*this);
}

void FlutterWindow::refuseFocus()
{
    sendViewFocus(kUnfocused); // Otherwise the app shows a cursor
}

bool FlutterWindow::hasSameEmbedder(const FlutterWindow &other) const
{
    return &m_embedder == &other.m_embedder;
}

void FlutterWindow::detach()
{
    hide();
    setParent(nullptr);
}

void FlutterWindow::release()
{
    detach();
    m_embedder.releaseWindow(*this);
}

void FlutterWindow::setNextFocusReason(Qt::FocusReason reason)
{
    m_nextFocusReason = reason;
}

bool FlutterWindow::event(QEvent *ev)
{
    switch (ev->type()) {
    case QEvent::PlatformSurface: {
        // Closing the top-level destroys the surface of an embedded window
        const auto type = static_cast<QPlatformSurfaceEvent *>(ev)->surfaceEventType();
        const bool created = type == QPlatformSurfaceEvent::SurfaceCreated;
        {
            QMutexLocker locker(&m_surfaceMutex);
            m_hasSurface = created;
            m_canSwap = false;
        }
        // The frames rendered without it were lost
        if (created && m_embedder.engine())
            FlutterEngineScheduleFrame(m_embedder.engine());
        break;
    }
    case QEvent::ShortcutOverride:
        // Otherwise the shortcuts of the surrounding widgets steal keys like Ctrl+C from the text fields
        if (PlatformView *view = m_embedder.m_platformViews->focusedView()) {
            ev->ignore();
            view->handleEvent(*ev);
            m_overrodeShortcut = ev->isAccepted();
            return m_overrodeShortcut;
        }
        if (m_embedder.m_textInput->query(m_id, Qt::ImEnabled).toBool()
            && QInputControl::isCommonTextEditShortcut(static_cast<QKeyEvent *>(ev))) {
            m_overrodeShortcut = true;
            ev->accept();
            return true;
        }
        break;
    case QEvent::InputMethodQuery: {
        auto queryEvent = static_cast<QInputMethodQueryEvent *>(ev);
        if (m_embedder.m_platformViews->handleInputMethodQuery(*queryEvent))
            return true;

        const auto queries = queryEvent->queries();
        for (uint bit = 1; bit; bit <<= 1) {
            const auto query = Qt::InputMethodQuery(bit);
            if (queries & query)
                queryEvent->setValue(query, m_embedder.m_textInput->query(m_id, query));
        }
        queryEvent->accept();
        return true;
    }
    case QEvent::InputMethod:
        // Queued, so it doesn't overtake the text of the previous keys
        if (!m_embedder.m_textInput->isResetting())
            enqueueInput({ .inputMethodEvent = std::shared_ptr<QInputMethodEvent>(static_cast<QInputMethodEvent *>(ev)->clone()) });
        ev->accept();
        return true;
    case QEvent::DevicePixelRatioChange:
        sendSizeMetrics(size());
        break;
    case QEvent::Enter:
        m_embedder.m_pointerInput->handleEnter(*this, static_cast<QEnterEvent *>(ev)->position());
        break;
    case QEvent::Leave:
        m_embedder.m_pointerInput->handleLeave(*this);
        break;
    case QEvent::NativeGesture:
        m_embedder.m_pointerInput->handleGestureEvent(*this, *static_cast<QNativeGestureEvent *>(ev));
        return true;
    default:
        break;
    }

    return QWindow::event(ev);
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

    const qreal pixelRatio = viewPixelRatio();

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

    if (m_id == 0)
        m_embedder.m_platformViews->updatePixelRatio();
}

void FlutterWindow::keyPressEvent(QKeyEvent *ev)
{
    sendKeyEventToFlutter(ev);
}

void FlutterWindow::keyReleaseEvent(QKeyEvent *ev)
{
    sendKeyEventToFlutter(ev);
}

void FlutterWindow::mousePressEvent(QMouseEvent *ev)
{
    // Window managers only activate top-levels
    if (!m_host && !isTopLevel() && QGuiApplication::focusWindow() != this)
        requestActivate();

    m_embedder.m_pointerInput->handleMouseEvent(*this, *ev);
}

void FlutterWindow::mouseReleaseEvent(QMouseEvent *ev)
{
    m_embedder.m_pointerInput->handleMouseEvent(*this, *ev);
}

void FlutterWindow::mouseDoubleClickEvent(QMouseEvent *)
{
    // Qt already sent a press for it, a second one would abort the engine
}

void FlutterWindow::mouseMoveEvent(QMouseEvent *ev)
{
    m_embedder.m_pointerInput->handleMouseEvent(*this, *ev);
}

void FlutterWindow::wheelEvent(QWheelEvent *ev)
{
    m_embedder.m_pointerInput->handleWheelEvent(*this, *ev);
}

void FlutterWindow::sendKeyEventToFlutter(QKeyEvent *ev)
{
    const bool overrodeShortcut = std::exchange(m_overrodeShortcut, false);
    if (!m_embedder.engine())
        return;

    const quint64 physical = physicalKey(ev);
    quint64 logical = logicalKey(ev);
    if (!physical || !logical)
        return;

    // The framework asserts that a key keeps its logical key until released, even if shift changes meanwhile
    const bool isDown = ev->type() == QEvent::KeyPress;
    const auto pressed = m_pressedKeys.constFind(physical);
    const bool wasDown = pressed != m_pressedKeys.constEnd();
    if (wasDown)
        logical = *pressed;

    if (isDown) {
        m_pressedKeys.insert(physical, logical);
    } else {
        // X11 also sends a release for each auto-repeat
        if (!wasDown || ev->isAutoRepeat())
            return;
        m_pressedKeys.remove(physical);
    }

    PendingInput message = {
        .type = !isDown ? kFlutterKeyEventTypeUp
            : wasDown   ? kFlutterKeyEventTypeRepeat
                        : kFlutterKeyEventTypeDown,
        .physical = physical,
        .logical = logical,
        .timestamp = Embedder::timestamp(),
        .qtKey = ev->key(),
        .modifiers = ev->modifiers(),
        .rawMessage = rawKeyMessage(ev, logical),
        .qtEvent = std::shared_ptr<QKeyEvent>(ev->clone()),
        .overrodeShortcut = overrodeShortcut,
    };
    if (isDown)
        message.text = ev->text();

    enqueueInput(message);
}

void FlutterWindow::enqueueInput(const PendingInput &message)
{
    m_pendingInput.enqueue(message);
    sendPendingInput();
}

/// Text is only inserted after the framework replies that it didn't use the key as a shortcut.
/// Sends one key at a time, otherwise a backspace could reach the framework before the text it should delete.
void FlutterWindow::sendPendingInput()
{
    while (m_embedder.engine() && !m_waitingForKeyReply && !m_pendingInput.isEmpty()) {
        const PendingInput message = m_pendingInput.dequeue();
        if (message.inputMethodEvent) {
            if (PlatformView *view = m_embedder.m_platformViews->focusedView()) {
                view->handleEvent(*message.inputMethodEvent);
                continue;
            }
            m_embedder.m_textInput->handleInputMethodEvent(m_id, *message.inputMethodEvent);
            continue;
        }

        if (sendToPlatformView(message))
            continue;

        const QByteArray character = message.text.toUtf8();

        FlutterKeyEvent event = {};
        event.struct_size = sizeof(event);
        event.timestamp = double(message.timestamp);
        event.type = message.type;
        event.physical = message.physical;
        event.logical = message.logical;
        event.character = character.isEmpty() ? nullptr : character.constData();
        event.synthesized = message.synthesized;
        event.device_type = kFlutterKeyEventDeviceTypeKeyboard;
        FlutterEngineSendKeyEvent(m_embedder.engine(), &event, nullptr, nullptr);

        // The framework dispatches the synthesized ones without waiting for the legacy message
        if (message.synthesized)
            continue;

        // It holds the others until it gets it, see https://github.com/flutter/flutter/issues/132433
        m_waitingForKeyReply = true;
        m_embedder.binaryMessenger()->Send(
            "flutter/keyevent", reinterpret_cast<const uint8_t *>(message.rawMessage.constData()),
            size_t(message.rawMessage.size()), [window = QPointer(this), message](const uint8_t *data, size_t size) {
                const auto json = QByteArray::fromRawData(reinterpret_cast<const char *>(data), qsizetype(size));
                if (window)
                    window->onKeyReply(message, QJsonDocument::fromJson(json)["handled"].toBool());
            });
    }
}

bool FlutterWindow::sendToPlatformView(const PendingInput &message)
{
    const bool wasUsed = m_platformViewKeys.contains(message.physical);
    if (message.type == kFlutterKeyEventTypeUp)
        m_platformViewKeys.remove(message.physical);

    // Flutter keeps getting the keys that it already has as pressed
    PlatformView *view = m_embedder.m_platformViews->focusedView();
    const bool isFlutterRepeat = message.type == kFlutterKeyEventTypeRepeat && !wasUsed;
    if (!view || message.synthesized || isFlutterRepeat)
        return wasUsed;

    const std::unique_ptr<QKeyEvent> ev(message.qtEvent->clone());
    ev->ignore();
    view->handleEvent(*ev);
    if (message.type == kFlutterKeyEventTypeDown && ev->isAccepted()) {
        m_platformViewKeys.insert(message.physical);
        return true;
    }
    return wasUsed;
}

void FlutterWindow::onKeyReply(const PendingInput &message, bool handled)
{
    m_waitingForKeyReply = false;
    const bool isUp = message.type == kFlutterKeyEventTypeUp;
    if (!handled && !isUp)
        handled = m_embedder.m_textInput->handleKeyPress(m_id, message.qtKey, message.modifiers, message.text);

    sendPendingInput();

    const bool isTab = message.qtKey == Qt::Key_Tab || message.qtKey == Qt::Key_Backtab;
    if (isTab && !handled && message.type != kFlutterKeyEventTypeUp
        && !(message.modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && isViewFocused()) {
        Q_EMIT focusLeft(message.qtKey == Qt::Key_Tab && !(message.modifiers & Qt::ShiftModifier));
        return;
    }

    // Queued, as the engine can't be shut down from one of its tasks
    if ((!handled || isUp) && message.qtEvent)
        QMetaObject::invokeMethod(this, [this, message] { returnKey(message); }, Qt::QueuedConnection);
}

void FlutterWindow::returnKey(const PendingInput &message)
{
    const bool isUp = message.type == kFlutterKeyEventTypeUp;
    if (isUp && !m_returnedKeys.remove(message.physical))
        return;

    if (!isViewFocused())
        return;

    QKeyEvent &ev = *message.qtEvent;
    if (message.overrodeShortcut) {
        QKeyEvent shortcut(QEvent::ShortcutOverride, ev.key(), ev.modifiers(), ev.nativeScanCode(), ev.nativeVirtualKey(),
                           ev.nativeModifiers(), ev.text(), ev.isAutoRepeat(), ev.count());
        if (QGuiApplicationPrivate::instance()->shortcutMap.tryShortcut(&shortcut))
            return;
    }

    if (m_host) {
        if (!isUp)
            m_returnedKeys.insert(message.physical);
        m_host->returnKey(ev);
    } else if (QWindow *parentWindow = parent()) {
        if (!isUp)
            m_returnedKeys.insert(message.physical);
        QCoreApplication::sendEvent(parentWindow, &ev);
    }
}

void FlutterWindow::sendViewFocus(FlutterViewFocusState state, FlutterViewFocusDirection direction)
{
    if (!m_embedder.engine())
        return;

    FlutterViewFocusEvent event = {};
    event.struct_size = sizeof(event);
    event.view_id = m_id;
    event.state = state;
    event.direction = direction;
    if (FlutterEngineSendViewFocusEvent(m_embedder.engine(), &event) != kSuccess)
        qWarning() << "FlutterWindow: Failed to send view focus event";
}

void FlutterWindow::handleFocusRequest(FlutterViewFocusDirection direction)
{
    // Flutter drops the focus events sent before it built the view, so it can ask for what it already has
    if (isViewFocused()) {
        sendViewFocus(kFocused, direction);
        return;
    }

    if (m_offscreenTarget) {
        Q_EMIT focusRequested();
        return;
    }

    if (!isVisible())
        return;

    const auto focused = qobject_cast<FlutterWindow *>(QGuiApplication::focusWindow());
    if (isTopLevel() || (focused && &focused->m_embedder == &m_embedder))
        requestActivate();
    else
        Q_EMIT focusRequested();
}

void FlutterWindow::focusInEvent(QFocusEvent *ev)
{
    const auto nextReason = std::exchange(m_nextFocusReason, Qt::NoFocusReason);
    const auto reason = nextReason == Qt::NoFocusReason ? ev->reason() : nextReason;
    sendViewFocus(kFocused,
                  reason == Qt::TabFocusReason           ? kForward
                      : reason == Qt::BacktabFocusReason ? kBackward
                                                         : kUndefined);
    QWindow::focusInEvent(ev);
}

void FlutterWindow::focusOutEvent(QFocusEvent *ev)
{
    // Their releases will go to another window
    const auto pressedKeys = std::exchange(m_pressedKeys, {});
    for (auto it = pressedKeys.cbegin(); it != pressedKeys.cend(); ++it) {
        enqueueInput({ .type = kFlutterKeyEventTypeUp,
                       .physical = it.key(),
                       .logical = it.value(),
                       .timestamp = Embedder::timestamp(),
                       .synthesized = true });
    }

    sendViewFocus(kUnfocused);
    QWindow::focusOutEvent(ev);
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
    QMutexLocker locker(&m_surfaceMutex);
    m_canSwap = m_hasSurface;
    if (m_hasSurface)
        return glContext()->makeCurrent(this);
    return glContext()->makeCurrent(m_embedder.m_fallbackSurface);
}

void FlutterWindow::swapBuffers()
{
    if (m_offscreenTarget) {
        m_offscreenTarget->present();
        QMetaObject::invokeMethod(this, &FlutterWindow::frameReady, Qt::QueuedConnection);
        return;
    }

    QMutexLocker locker(&m_surfaceMutex);
    if (m_canSwap && glContext()->surface() == this)
        glContext()->swapBuffers(this);
}
