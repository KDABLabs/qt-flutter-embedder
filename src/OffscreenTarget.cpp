/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "OffscreenTarget.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <private/qopenglcontext_p.h>

using namespace KDAB;

namespace {
/// Skia caches the GL state, so it must not see our changes
class StateSaver
{
public:
    explicit StateSaver(QOpenGLExtraFunctions &gl)
        : m_gl(gl)
        , m_scissor(gl.glIsEnabled(GL_SCISSOR_TEST))
    {
        gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &m_drawFramebuffer);
        gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &m_readFramebuffer);
        gl.glGetIntegerv(GL_RENDERBUFFER_BINDING, &m_renderbuffer);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &m_texture);
        gl.glDisable(GL_SCISSOR_TEST);
    }

    ~StateSaver()
    {
        m_gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(m_drawFramebuffer));
        m_gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(m_readFramebuffer));
        m_gl.glBindRenderbuffer(GL_RENDERBUFFER, GLuint(m_renderbuffer));
        m_gl.glBindTexture(GL_TEXTURE_2D, GLuint(m_texture));
        if (m_scissor)
            m_gl.glEnable(GL_SCISSOR_TEST);
    }

    Q_DISABLE_COPY_MOVE(StateSaver)

private:
    QOpenGLExtraFunctions &m_gl;
    const bool m_scissor;
    GLint m_drawFramebuffer = 0;
    GLint m_readFramebuffer = 0;
    GLint m_renderbuffer = 0;
    GLint m_texture = 0;
};
}

OffscreenTarget::Frame::~Frame()
{
    // Without a context the fence is only deleted along with the share group
    auto context = QOpenGLContext::currentContext();
    if (fence && context && context->shareGroup() == guard->group())
        context->extraFunctions()->glDeleteSync(fence);
    guard->free();
}

GLuint OffscreenTarget::Frame::texture() const
{
    return guard->id();
}

OffscreenTarget::~OffscreenTarget()
{
    if (!m_context || QOpenGLContext::currentContext() != m_context)
        return;

    auto gl = m_context->extraFunctions();
    gl->glDeleteFramebuffers(1, &m_framebuffer);
    gl->glDeleteFramebuffers(1, &m_copyFramebuffer);
    gl->glDeleteRenderbuffers(1, &m_colorBuffer);
    gl->glDeleteRenderbuffers(1, &m_depthStencilBuffer);
}

GLuint OffscreenTarget::framebuffer(QSize size)
{
    if (size == m_size)
        return m_framebuffer;

    m_context = QOpenGLContext::currentContext();
    QOpenGLExtraFunctions &gl = *m_context->extraFunctions();
    const StateSaver state(gl);
    if (!m_framebuffer) {
        gl.glGenFramebuffers(1, &m_framebuffer);
        gl.glGenFramebuffers(1, &m_copyFramebuffer);
        gl.glGenRenderbuffers(1, &m_colorBuffer);
        gl.glGenRenderbuffers(1, &m_depthStencilBuffer);
    }

    m_size = size;
    gl.glBindRenderbuffer(GL_RENDERBUFFER, m_colorBuffer);
    gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.width(), size.height());
    gl.glBindRenderbuffer(GL_RENDERBUFFER, m_depthStencilBuffer);
    gl.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size.width(), size.height());
    gl.glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_colorBuffer);
    gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_depthStencilBuffer);
    if (gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        qWarning("OffscreenTarget: incomplete framebuffer");

    return m_framebuffer;
}

void OffscreenTarget::present()
{
    if (!m_framebuffer)
        return;

    QOpenGLExtraFunctions &gl = *m_context->extraFunctions();
    const StateSaver state(gl);
    const auto frame = unusedFrame(gl);

    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, m_framebuffer);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_copyFramebuffer);
    gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame->texture(), 0);
    gl.glBlitFramebuffer(0, 0, m_size.width(), m_size.height(), 0, 0, m_size.width(), m_size.height(),
                         GL_COLOR_BUFFER_BIT, GL_NEAREST);

    if (frame->fence)
        gl.glDeleteSync(frame->fence);
    frame->fence = gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    gl.glFlush(); // Otherwise the other context could wait forever

    const QMutexLocker locker(&m_latestMutex);
    m_latest = frame;
}

std::shared_ptr<OffscreenTarget::Frame> OffscreenTarget::latestFrame()
{
    const QMutexLocker locker(&m_latestMutex);
    if (m_latest)
        QOpenGLContext::currentContext()->extraFunctions()->glWaitSync(m_latest->fence, 0, GL_TIMEOUT_IGNORED);
    return m_latest;
}

std::shared_ptr<OffscreenTarget::Frame> OffscreenTarget::unusedFrame(QOpenGLExtraFunctions &gl)
{
    m_frames.removeIf([this](const auto &frame) { return frame->size != m_size; });
    for (const auto &frame : std::as_const(m_frames)) {
        if (frame.use_count() == 1) // Neither the latest, nor being shown
            return frame;
    }

    GLuint texture = 0;
    gl.glGenTextures(1, &texture);
    gl.glBindTexture(GL_TEXTURE_2D, texture);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_size.width(), m_size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    auto frame = std::make_shared<Frame>();
    frame->size = m_size;
    frame->guard = new QOpenGLSharedResourceGuard(m_context, texture, [](QOpenGLFunctions *functions, GLuint id) {
        functions->glDeleteTextures(1, &id);
    });
    m_frames << frame;
    return frame;
}
