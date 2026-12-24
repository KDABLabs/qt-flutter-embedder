/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include "PlatformView.h"

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>

#include <map>
#include <memory>
#include <string>

namespace KDAB {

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

private:
    using Result = flutter::MethodResult<flutter::EncodableValue>;
    struct View
    {
        std::unique_ptr<PlatformView> view;
        QSizeF size;
    };

    void handleMethod(const std::string &method, const flutter::EncodableValue &args, Result &);
    void create(const flutter::EncodableMap &args, Result &);
    void resize(const flutter::EncodableMap &args, Result &);
    void touch(const flutter::EncodableList &args, Result &);
    View *find(int64_t id);

    Embedder &m_embedder;
    qreal m_pixelRatio = 0;
    std::map<std::string, PlatformViewFactory> m_factories;
    std::map<int64_t, View> m_views;
};
}
