/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "FlutterWindow.h"
#include "Embedder.h"
#include "TextInput.h"
#include "3rdparty/flutter/key_mapping.h"
#include "binary_messenger_impl.h"

#include <QDebug>
#include <QInputMethodEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QPointer>

#include <utility>

using namespace KDAB;

static FlutterViewId s_nextId = 0;

// Flutter has a range of key ids for each platform, these are for keys missing from its tables
static constexpr quint64 s_gtkPlane = 0x1500000000;
static constexpr quint64 s_qtPlane = 0x1900000000; // Not used by Flutter

/// In microseconds, while the engine clock is in nanoseconds
static size_t engineTimestamp()
{
    return size_t(FlutterEngineGetCurrentTime() / 1000);
}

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
    , m_id(s_nextId++)
{
    setFormat(embedder.surfaceFormat());
    setSurfaceType(QWindow::OpenGLSurface);
}

bool FlutterWindow::event(QEvent *ev)
{
    if (ev->type() == QEvent::InputMethodQuery) {
        auto queryEvent = static_cast<QInputMethodQueryEvent *>(ev);
        const auto queries = queryEvent->queries();
        for (uint bit = 1; bit; bit <<= 1) {
            const auto query = Qt::InputMethodQuery(bit);
            if (queries & query)
                queryEvent->setValue(query, m_embedder.m_textInput->query(m_id, query));
        }
        queryEvent->accept();
        return true;
    }

    if (ev->type() == QEvent::InputMethod) {
        // Queued, so it doesn't overtake the text of the previous keys
        if (!m_embedder.m_textInput->isResetting())
            enqueueInput({ .inputMethodEvent = std::shared_ptr<QInputMethodEvent>(static_cast<QInputMethodEvent *>(ev)->clone()) });
        ev->accept();
        return true;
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
    sendKeyEventToFlutter(ev);
}

void FlutterWindow::keyReleaseEvent(QKeyEvent *ev)
{
    sendKeyEventToFlutter(ev);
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

    event.timestamp = engineTimestamp();
    FlutterEngineSendPointerEvent(m_embedder.engine(), &event, 1);
}

void FlutterWindow::sendKeyEventToFlutter(QKeyEvent *ev)
{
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
        .timestamp = engineTimestamp(),
        .qtKey = ev->key(),
        .modifiers = ev->modifiers(),
        .rawMessage = rawKeyMessage(ev, logical),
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
            m_embedder.m_textInput->handleInputMethodEvent(m_id, *message.inputMethodEvent);
            continue;
        }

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

void FlutterWindow::onKeyReply(const PendingInput &message, bool handled)
{
    m_waitingForKeyReply = false;
    if (!handled && message.type != kFlutterKeyEventTypeUp)
        m_embedder.m_textInput->handleKeyPress(m_id, message.qtKey, message.modifiers, message.text);

    sendPendingInput();
}

void FlutterWindow::focusOutEvent(QFocusEvent *ev)
{
    // Their releases will go to another window
    const auto pressedKeys = std::exchange(m_pressedKeys, {});
    for (auto it = pressedKeys.cbegin(); it != pressedKeys.cend(); ++it) {
        enqueueInput({ .type = kFlutterKeyEventTypeUp,
                       .physical = it.key(),
                       .logical = it.value(),
                       .timestamp = engineTimestamp(),
                       .synthesized = true });
    }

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
    return glContext()->makeCurrent(this);
}
