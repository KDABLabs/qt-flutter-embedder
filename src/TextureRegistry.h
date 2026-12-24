/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QHash>
#include <QMutex>
#include <QSize>

#include <atomic>
#include <functional>
#include <memory>

#include <embedder.h>
#include <flutter_texture_registrar.h>

class QImage;
class QOpenGLSharedResourceGuard;

namespace KDAB {

/// A GL texture that's filled from the CPU.
/// To be used with Flutter's context current, except for the destructor.
class UploadedTexture
{
public:
    UploadedTexture() = default;
    ~UploadedTexture();

    /// The pixels are RGBA, premultiplied
    void upload(const void *pixels, QSize, int bytesPerLine);

    /// Fills the struct with this texture. Returns false if nothing was uploaded.
    bool describe(FlutterOpenGLTexture &) const;

private:
    Q_DISABLE_COPY_MOVE(UploadedTexture)
    QOpenGLSharedResourceGuard *m_guard = nullptr;
    QSize m_size;
};

/// The external textures of an engine. Thread-safe, unless stated otherwise.
class TextureRegistry : public std::enable_shared_from_this<TextureRegistry>
{
public:
    /// Called from the raster thread with Flutter's context current, when a new frame is needed.
    /// Returns false if there's nothing to show.
    using Provider = std::function<bool(QSize displaySize, FlutterOpenGLTexture &)>;

    /// The engine can only be used in the GUI thread. Textures added before are registered now.
    void setEngine(_FlutterEngine *);

    /// Returns the id for Flutter's Texture widget
    int64_t add(Provider);

    /// The callback is called when the provider won't be used anymore, usually from the raster thread
    void remove(int64_t id, std::function<void()> callback = {});

    void markFrameAvailable(int64_t id);

    /// Called from the raster thread
    bool provide(int64_t id, QSize displaySize, FlutterOpenGLTexture &) const;

private:
    void runInGuiThread(std::function<void(TextureRegistry &)>);
    void forget(int64_t id);

    _FlutterEngine *m_engine = nullptr; // Only for the GUI thread
    std::atomic<int64_t> m_lastId = 0;
    mutable QMutex m_mutex;
    QHash<int64_t, std::shared_ptr<Provider>> m_providers;
};
}

struct FlutterDesktopTextureRegistrar
{
    std::shared_ptr<KDAB::TextureRegistry> registry;
};
