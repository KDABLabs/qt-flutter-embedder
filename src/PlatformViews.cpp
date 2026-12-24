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

#include <flutter/standard_method_codec.h>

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
{
    flutter::MethodChannel<> channel(embedder.binaryMessenger(), "flutter/platform_views",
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

    if (method == "clearFocus" || method == "synchronizeToNativeViewHierarchy") {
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
        if (method == "dispose")
            m_views.erase(toInt(valueOf(*map, "id")).value_or(-1));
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
    m_views.erase(*id);

    m_pixelRatio = m_embedder.mainWindow().viewPixelRatio();
    auto view = factory->second(m_embedder, { .size = size, .pixelRatio = m_pixelRatio, .creationParams = params });
    if (!view) {
        result.Error("Creation Failed", "Could not create " + *viewType + ", see the log");
        return;
    }

    const int64_t textureId = view->textureId();
    m_views[*id] = { std::move(view), size };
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
