/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QSize>
#include <qopengl.h>

#include <cstdint>
#include <functional>
#include <memory>

class QImage;

namespace KDAB {
class Embedder;
class TextureRegistry;

/// Shows frames made in C++, such as video or a 3D scene, in Flutter's Texture widget.
/// Send id() to Dart through a platform channel, and use it as "Texture(textureId: id)".
///
/// The setters can be called from any thread. Each call replaces the frame, Flutter only shows the latest.
/// Can outlive the Embedder.
class ExternalTexture
{
public:
    explicit ExternalTexture(Embedder &);
    ~ExternalTexture();

    int64_t id() const;

    /// Any format works, but Format_RGBA8888_Premultiplied and Format_RGBX8888 avoid a conversion.
    /// If the image wraps memory you're going to change, pass a copy.
    void setImage(const QImage &);

    /// Shows a GL_RGBA8 texture without copying it. Its first row is shown at the top, and alpha is premultiplied.
    /// Call it with the context that rendered the texture current. That context must share with
    /// QOpenGLContext::globalShareContext().
    ///
    /// Don't change the texture until released is called, which can happen in any thread.
    void setTexture(GLuint texture, QSize, std::function<void()> released = {});

    /// Called when Flutter starts using a frame, usually from the raster thread. Rendering the next one
    /// only then avoids frames that are never shown. Set it before the first frame.
    void setFrameShownCallback(std::function<void()>);

private:
    Q_DISABLE_COPY_MOVE(ExternalTexture)
    struct State;
    std::shared_ptr<TextureRegistry> m_registry;
    std::shared_ptr<State> m_state;
    int64_t m_id = 0;
};
}
