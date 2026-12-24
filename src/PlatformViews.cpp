/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "PlatformViews.h"
#include "Embedder.h"
#include "FlutterWindow.h"
#include "PointerInput.h"
#include "TextInput.h"
#include "binary_messenger_impl.h"

#include <flutter/standard_message_codec.h>
#include <flutter/standard_method_codec.h>

#include <QInputMethodQueryEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QWheelEvent>

#include <optional>
#include <utility>

using namespace KDAB;
using flutter::EncodableList;
using flutter::EncodableMap;
using flutter::EncodableValue;

// From AndroidViewController
enum Action {
    ActionDown = 0,
    ActionUp = 1,
    ActionMove = 2,
    ActionCancel = 3,
    ActionPointerDown = 5,
    ActionPointerUp = 6
};
static constexpr int64_t s_mouseSource = 8194;

static const char s_channel[] = "flutter/platform_views";
static const char s_packageChannel[] = "qtembedder/platform_views"; // See packages/qtembedder

static std::optional<int64_t> toInt(const EncodableValue &value)
{
    if (std::holds_alternative<int32_t>(value) || std::holds_alternative<int64_t>(value))
        return value.LongValue();
    return {};
}

static std::optional<double> toDouble(const EncodableValue &value)
{
    if (const auto number = std::get_if<double>(&value))
        return *number;
    return toInt(value);
}

static const EncodableValue &valueOf(const EncodableMap &map, const char *key)
{
    static const EncodableValue null;
    const auto it = map.find(EncodableValue(key));
    return it == map.end() ? null : it->second;
}

static QSizeF sizeOf(const EncodableMap &args)
{
    return { toDouble(valueOf(args, "width")).value_or(0), toDouble(valueOf(args, "height")).value_or(0) };
}

static void badArguments(flutter::MethodResult<> &result)
{
    result.Error("Bad Arguments", "Missing or invalid arguments");
}

PlatformViews::PlatformViews(Embedder &embedder)
    : m_embedder(embedder)
    , m_hitTestContext(std::make_unique<QObject>())
{
    // Sent when the app starts, and again on each hot restart
    embedder.binaryMessenger()->SetMessageHandler(s_packageChannel, [this](const uint8_t *, size_t, const flutter::BinaryReply &reply) {
        m_hasDartPackage = true;
        m_hitTests.clear();
        m_waitingForHitTest = false;
        m_hitTestContext = std::make_unique<QObject>();
        reply(nullptr, 0);
    });

    flutter::MethodChannel<> channel(embedder.binaryMessenger(), s_channel,
                                     &flutter::StandardMethodCodec::GetInstance());
    channel.SetMethodCallHandler([this](const flutter::MethodCall<> &call, std::unique_ptr<Result> result) {
        handleMethod(call.method_name(), call.arguments() ? *call.arguments() : EncodableValue(), *result);
    });
}

void PlatformViews::registerType(const std::string &viewType, PlatformViewFactory factory)
{
    m_factories[viewType] = std::move(factory);
}

void PlatformViews::updatePixelRatio()
{
    const qreal pixelRatio = m_embedder.mainWindow().viewPixelRatio();
    if (std::exchange(m_pixelRatio, pixelRatio) == pixelRatio)
        return;

    for (const auto &[id, view] : m_views)
        view.view->resize(view.size, pixelRatio);
}

void PlatformViews::clear()
{
    m_views.clear();
    m_focusedView = -1;
    m_hoveredView = -1;
    m_mouse.reset();
    m_hitTests.clear();
}

void PlatformViews::erase(int64_t id)
{
    if (id == m_focusedView)
        setFocusedView(-1);
    if (id == m_hoveredView)
        m_hoveredView = -1;
    m_views.erase(id);
}

PlatformView *PlatformViews::focusedView() const
{
    const auto it = m_views.find(m_focusedView);
    return it == m_views.end() ? nullptr : it->second.view.get();
}

void PlatformViews::setFocusedView(int64_t id)
{
    if (id == m_focusedView)
        return;

    if (PlatformView *old = focusedView()) {
        QFocusEvent ev(QEvent::FocusOut);
        old->handleEvent(ev);
    }

    m_focusedView = id;
    if (PlatformView *view = focusedView()) {
        QFocusEvent ev(QEvent::FocusIn);
        view->handleEvent(ev);
    }
    m_embedder.m_textInput->updateInputMethod(Qt::ImQueryAll);
}

bool PlatformViews::handleInputMethodQuery(QInputMethodQueryEvent &ev)
{
    PlatformView *view = focusedView();
    if (!view)
        return false;

    view->handleEvent(ev);
    const QPointF offset = m_views.at(m_focusedView).offset;
    for (const auto query : { Qt::ImCursorRectangle, Qt::ImAnchorRectangle, Qt::ImInputItemClipRectangle }) {
        if (const QVariant value = ev.value(query); ev.queries() & query && value.isValid())
            ev.setValue(query, value.toRectF().translated(offset));
    }
    ev.accept();
    return true;
}

void PlatformViews::mouseMoved(const FlutterWindow &window, QPointF pos)
{
    m_mouse = HitTest { .window = window.id(), .pos = pos };
    updateHover();
}

void PlatformViews::mouseLeft()
{
    m_mouse.reset();
    hover(-1, {});
}

void PlatformViews::updateHover()
{
    if (!m_mouse || !m_hasDartPackage || (m_views.empty() && m_hitTests.isEmpty()))
        return;

    // Only the last position matters
    if (!m_hitTests.isEmpty() && !m_hitTests.last().wheelEvent)
        m_hitTests.removeLast();
    enqueueHitTest(*m_mouse);
}

bool PlatformViews::handleWheelEvent(const FlutterWindow &window, const QWheelEvent &ev)
{
    if (!m_hasDartPackage || (m_views.empty() && m_hitTests.isEmpty() && !m_waitingForHitTest))
        return false;

    enqueueHitTest({ .window = window.id(), .pos = ev.position(), .wheelEvent = std::shared_ptr<QWheelEvent>(ev.clone()) });
    return true;
}

void PlatformViews::enqueueHitTest(const HitTest &hitTest)
{
    m_hitTests.enqueue(hitTest);
    sendHitTest();
}

/// Sends one at a time, so that the moves are compressed if Flutter is busy
void PlatformViews::sendHitTest()
{
    if (m_waitingForHitTest || m_hitTests.isEmpty() || !m_embedder.engine())
        return;

    const HitTest hitTest = m_hitTests.dequeue();
    const auto &codec = flutter::StandardMessageCodec::GetInstance();
    const auto message = codec.EncodeMessage(EncodableValue(EncodableList { EncodableValue(int64_t(hitTest.window)),
                                                             EncodableValue(hitTest.pos.x()), EncodableValue(hitTest.pos.y()) }));
    m_waitingForHitTest = true;
    m_embedder.binaryMessenger()->Send(
        s_packageChannel, message->data(), message->size(),
        [this, hitTest, context = QPointer(m_hitTestContext.get()), &codec](const uint8_t *data, size_t size) {
            if (!context)
                return;

            m_waitingForHitTest = false;
            const auto reply = size ? codec.DecodeMessage(data, size) : nullptr;
            const auto list = reply ? std::get_if<EncodableList>(reply.get()) : nullptr;
            if (list && list->size() == 3)
                onHitTestReply(hitTest, toInt((*list)[0]).value_or(-1), { toDouble((*list)[1]).value_or(0), toDouble((*list)[2]).value_or(0) });
            else
                onHitTestReply(hitTest, -1, {});
            sendHitTest();
        });
}

void PlatformViews::onHitTestReply(const HitTest &hitTest, int64_t id, QPointF pos)
{
    if (!hitTest.wheelEvent) {
        // It can have left or been pressed meanwhile
        if (m_mouse && m_mouse->window == hitTest.window && !m_embedder.m_pointerInput->isPressed())
            hover(id, pos);
        return;
    }

    const QWheelEvent &ev = *hitTest.wheelEvent;
    const View *view = find(id);
    if (view && sendWheelEvent(ev, *view->view, pos))
        return;

    if (const FlutterWindow *window = m_embedder.windowForId(hitTest.window))
        m_embedder.m_pointerInput->sendWheelEvent(*window, ev);
}

void PlatformViews::hover(int64_t id, QPointF pos)
{
    const int64_t oldId = std::exchange(m_hoveredView, id);
    if (const View *old = find(oldId); old && oldId != id) {
        QEvent leave(QEvent::Leave);
        old->view->handleEvent(leave);
    }

    if (const View *view = find(id)) {
        QMouseEvent move(QEvent::MouseMove, pos, pos, Qt::NoButton, Qt::NoButton, QGuiApplication::keyboardModifiers());
        view->view->handleEvent(move);
        if (oldId != id)
            updateCursor(); // When it leaves, Flutter sets it
    }
}

void PlatformViews::updateCursor()
{
    const View *view = find(m_hoveredView);
    FlutterWindow *window = m_mouse ? m_embedder.windowForId(m_mouse->window) : nullptr;
    if (view && window)
        window->setViewCursor(view->view->cursor());
}

bool PlatformViews::sendWheelEvent(const QWheelEvent &ev, PlatformView &view, QPointF pos)
{
    // Once Flutter starts scrolling with a trackpad, it gets the rest of the gesture
    const bool isPanning = ev.phase() != Qt::NoScrollPhase && m_embedder.m_pointerInput->isPanning();
    const bool isEnd = ev.phase() == Qt::ScrollEnd;
    if (isPanning && !isEnd)
        return false;

    QWheelEvent local(pos, pos, ev.pixelDelta(), ev.angleDelta(), ev.buttons(), ev.modifiers(), ev.phase(), ev.inverted(), ev.source(),
                      ev.pointingDevice());
    local.setTimestamp(ev.timestamp());
    local.ignore();
    view.handleEvent(local);

    // Flutter would start scrolling, but it's not known yet whether the view uses it
    const bool isEmptyBegin = ev.phase() == Qt::ScrollBegin && ev.pixelDelta().isNull() && ev.angleDelta().isNull();
    return (local.isAccepted() && !isPanning) || isEmptyBegin;
}

PlatformViews::View *PlatformViews::find(int64_t id)
{
    const auto it = m_views.find(id);
    return it == m_views.end() ? nullptr : &it->second;
}

void PlatformViews::handleMethod(const std::string &method, const EncodableValue &args, Result &result)
{
    if (method == "touch") {
        if (const auto list = std::get_if<EncodableList>(&args))
            touch(*list, result);
        else
            badArguments(result);
        return;
    }

    if (method == "clearFocus") {
        // It can come after another one got the focus
        if (toInt(args) == m_focusedView)
            setFocusedView(-1);
        result.Success();
        return;
    }

    if (method == "synchronizeToNativeViewHierarchy") {
        result.Success();
        return;
    }

    if (method != "create" && method != "resize" && method != "dispose" && method != "offset" && method != "setDirection"
        && method != "rejectGesture") {
        result.NotImplemented();
        return;
    }

    const auto map = std::get_if<EncodableMap>(&args);
    if (!map) {
        badArguments(result);
        return;
    }

    if (method == "create") {
        create(*map, result);
    } else if (method == "resize") {
        resize(*map, result);
    } else {
        const int64_t id = toInt(valueOf(*map, "id")).value_or(-1);
        if (method == "dispose") {
            erase(id);
        } else if (View *view = find(id); view && method == "offset") {
            view->offset = { toDouble(valueOf(*map, "left")).value_or(0), toDouble(valueOf(*map, "top")).value_or(0) };
            updateHover();
        }
        result.Success();
    }
}

void PlatformViews::create(const EncodableMap &args, Result &result)
{
    if (valueOf(args, "hybrid") == EncodableValue(true)) {
        result.Error("Unsupported", "Hybrid composition isn't supported, use AndroidView or initSurfaceAndroidView()");
        return;
    }

    const auto id = toInt(valueOf(args, "id"));
    const auto viewType = std::get_if<std::string>(&valueOf(args, "viewType"));
    const QSizeF size = sizeOf(args);
    if (!id || !viewType || size.isEmpty()) {
        badArguments(result);
        return;
    }

    const auto factory = m_factories.find(*viewType);
    if (factory == m_factories.end()) {
        result.Error("Unknown View Type", "Use Embedder::registerViewType() for " + *viewType);
        return;
    }

    QByteArray params;
    if (const auto bytes = std::get_if<std::vector<uint8_t>>(&valueOf(args, "params")))
        params = QByteArray(reinterpret_cast<const char *>(bytes->data()), qsizetype(bytes->size()));

    // After a hot restart the ids start over, and the old views were never disposed
    erase(*id);

    m_pixelRatio = m_embedder.mainWindow().viewPixelRatio();
    auto view = factory->second(m_embedder, { .size = size, .pixelRatio = m_pixelRatio, .creationParams = params });
    if (!view) {
        result.Error("Creation Failed", "Could not create " + *viewType + ", see the log");
        return;
    }

    const int64_t textureId = view->textureId();
    view->cursorChanged = [this, id = *id] {
        if (id == m_hoveredView)
            updateCursor();
    };
    view->focusRequested = [this, id = *id] {
        if (id == m_focusedView || !m_embedder.engine())
            return;
        flutter::MethodChannel<> channel(m_embedder.binaryMessenger(), s_channel, &flutter::StandardMethodCodec::GetInstance());
        channel.InvokeMethod("viewFocused", std::make_unique<EncodableValue>(id));
    };
    m_views[*id] = { std::move(view), size, {} };
    result.Success(EncodableValue(textureId));
}

void PlatformViews::resize(const EncodableMap &args, Result &result)
{
    View *view = find(toInt(valueOf(args, "id")).value_or(-1));
    const QSizeF size = sizeOf(args);
    if (!view || size.isEmpty()) {
        badArguments(result);
        return;
    }

    view->size = size;
    view->view->resize(size, m_pixelRatio);
    result.Success(EncodableValue(EncodableMap {
        { EncodableValue("width"), EncodableValue(size.width()) },
        { EncodableValue("height"), EncodableValue(size.height()) },
    }));
}

/// The arguments are the ones of Android's MotionEvent.obtain()
void PlatformViews::touch(const EncodableList &args, Result &result)
{
    if (args.size() < 16) {
        badArguments(result);
        return;
    }

    const auto id = toInt(args[0]);
    const auto downTime = toInt(args[1]);
    const auto eventTime = toInt(args[2]);
    const auto action = toInt(args[3]);
    const auto properties = std::get_if<EncodableList>(&args[5]);
    const auto coords = std::get_if<EncodableList>(&args[6]);
    const auto source = toInt(args[13]);
    if (!id || !downTime || !eventTime || !action || !properties || !coords || !source || properties->size() != coords->size()) {
        badArguments(result);
        return;
    }

    const int64_t kind = *action & 0xff;
    const size_t changed = size_t(*action >> 8);

    PlatformViewInput input;
    input.timestamp = ulong(*eventTime);
    input.isCanceled = kind == ActionCancel;
    // Flutter doesn't send the button
    if (*source == s_mouseSource)
        input.mouseButton = m_embedder.m_pointerInput->buttonPressedAt(*downTime);

    for (size_t i = 0; i < coords->size(); ++i) {
        const auto property = std::get_if<EncodableList>(&(*properties)[i]);
        const auto coord = std::get_if<EncodableList>(&(*coords)[i]);
        if (!property || property->empty() || !coord || coord->size() < 9) {
            badArguments(result);
            return;
        }

        PlatformViewInput::Point point;
        point.id = int(toInt((*property)[0]).value_or(0));
        point.pressure = toDouble((*coord)[1]).value_or(1);
        point.pos = { toDouble((*coord)[7]).value_or(0), toDouble((*coord)[8]).value_or(0) };

        const bool isChanged = i == changed;
        if (kind == ActionMove)
            point.state = QEventPoint::State::Updated;
        else if (isChanged && (kind == ActionDown || kind == ActionPointerDown))
            point.state = QEventPoint::State::Pressed;
        else if (isChanged && (kind == ActionUp || kind == ActionPointerUp))
            point.state = QEventPoint::State::Released;
        else
            point.state = QEventPoint::State::Stationary;
        input.points << point;
    }

    if (View *view = find(*id); view && !input.points.isEmpty())
        view->view->handleInput(input);
    result.Success();
}
