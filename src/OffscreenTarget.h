/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QList>
#include <QMutex>
#include <QSize>
#include <qopengl.h>

#include <memory>

class QOpenGLContext;
class QOpenGLExtraFunctions;
class QOpenGLSharedResourceGuard;

namespace KDAB {

/// Where a view is rendered when it isn't shown in its own window.
/// Each frame is copied to a texture, which can be used by any context sharing with Flutter's.
class OffscreenTarget
{
public:
    /// Can be released in any thread
    struct Frame
    {
        ~Frame();
        GLuint texture() const;

        QSize size;
        GLsync fence = nullptr;
        QOpenGLSharedResourceGuard *guard = nullptr;
    };

    /// Needs Flutter's context to be current, otherwise the framebuffers live until it's destroyed
    ~OffscreenTarget();

    /// Returns the framebuffer to render to. Called with Flutter's context current.
    GLuint framebuffer(QSize);

    /// Makes what was rendered the latest frame. Called with Flutter's context current.
    void present();

    /// Returns the latest frame, nullptr if there's none. The current context waits until it's rendered.
    std::shared_ptr<Frame> latestFrame();

private:
    std::shared_ptr<Frame> unusedFrame(QOpenGLExtraFunctions &);

    QOpenGLContext *m_context = nullptr;
    GLuint m_framebuffer = 0;
    GLuint m_copyFramebuffer = 0;
    GLuint m_colorBuffer = 0;
    GLuint m_depthStencilBuffer = 0;
    QSize m_size;
    QList<std::shared_ptr<Frame>> m_frames;

    QMutex m_latestMutex;
    std::shared_ptr<Frame> m_latest;
};
}
