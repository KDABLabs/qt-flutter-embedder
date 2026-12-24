/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include "PlatformView.h"

#include <embedder.h>
#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>

#include <QObject>
#include <QQueue>

#include <map>
#include <memory>
#include <optional>
#include <string>

class QInputMethodQueryEvent;
class QWheelEvent;

namespace KDAB {
class FlutterWindow;

/// Implements the flutter/platform_views channel, using the messages for Android,
/// as that's the only platform where the framework supports textures.
class PlatformViews
{
public:
    explicit PlatformViews(Embedder &);

    void registerType(const std::string &viewType, PlatformViewFactory);

    /// The scale of the main window changed
    void updatePixelRatio();

    /// Destroys the views, but keeps the types
    void clear();

    /// The view with the keyboard focus, nullptr if it's somewhere else
    PlatformView *focusedView() const;
    /// Pass -1 if none
    void setFocusedView(int64_t id);
    /// Returns false if no view has the focus
    bool handleInputMethodQuery(QInputMethodQueryEvent &);

    // Flutter doesn't forward these to the views, so it's asked what's under the mouse.
    // Only works if the app uses the qtembedder Dart package, otherwise all go to Flutter.
    void mouseMoved(const FlutterWindow &, QPointF pos);
    void mouseLeft();
    /// Call when something moved under the mouse
    void updateHover();
    /// Returns false if it should go directly to Flutter
    bool handleWheelEvent(const FlutterWindow &, const QWheelEvent &);

private:
    using Result = flutter::MethodResult<flutter::EncodableValue>;
    struct View
    {
        std::unique_ptr<PlatformView> view;
        QSizeF size;
        QPointF offset; // In the window
    };

    struct HitTest
    {
        FlutterViewId window;
        QPointF pos;
        std::shared_ptr<QWheelEvent> wheelEvent; // Not set for hover
    };

    void handleMethod(const std::string &method, const flutter::EncodableValue &args, Result &);
    void create(const flutter::EncodableMap &args, Result &);
    void resize(const flutter::EncodableMap &args, Result &);
    void touch(const flutter::EncodableList &args, Result &);
    View *find(int64_t id);
    void erase(int64_t id);

    void enqueueHitTest(const HitTest &);
    void sendHitTest();
    /// The id is -1 if there's no platform view there
    void onHitTestReply(const HitTest &, int64_t id, QPointF pos);
    void hover(int64_t id, QPointF pos);
    /// Returns whether it was used by the view
    bool sendWheelEvent(const QWheelEvent &, PlatformView &, QPointF pos);
    void updateCursor();

    Embedder &m_embedder;
    qreal m_pixelRatio = 0;
    std::map<std::string, PlatformViewFactory> m_factories;
    std::map<int64_t, View> m_views;
    int64_t m_focusedView = -1;

    bool m_hasDartPackage = false;
    std::optional<HitTest> m_mouse;
    int64_t m_hoveredView = -1;
    QQueue<HitTest> m_hitTests;
    bool m_waitingForHitTest = false;
    std::unique_ptr<QObject> m_hitTestContext; // Replaced to ignore the replies of the ones already sent
};
}
