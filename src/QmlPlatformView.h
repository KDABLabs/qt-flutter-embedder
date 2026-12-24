/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include "PlatformView.h"

#include <QUrl>

class QQmlEngine;

namespace KDAB {

/// Shows a QML file in Flutter's AndroidView widget.
/// Only repaints when the scene changes, and not faster than Flutter shows it.
class QmlPlatformView : public PlatformView
{
public:
    /// The root of the QML file must be an Item, and gets the size of the widget. The url must be local.
    /// The widget's creationParams set its properties, if they're a map using StandardMessageCodec.
    ///
    /// If an engine is passed it must outlive the Embedder.
    static void registerType(Embedder &, const std::string &viewType, const QUrl &, QQmlEngine * = nullptr);

    ~QmlPlatformView() override;

    int64_t textureId() const override;
    void resize(QSizeF, qreal pixelRatio) override;
    void handleInput(const PlatformViewInput &) override;
    void handleEvent(QEvent &) override;
    QCursor cursor() const override;

private:
    class Scene;
    explicit QmlPlatformView(Scene *);
    static std::unique_ptr<PlatformView> create(Embedder &, const Args &, const QUrl &, QQmlEngine &);

    Scene *m_scene; // Outlives us, while Flutter is still using its textures
};
}
