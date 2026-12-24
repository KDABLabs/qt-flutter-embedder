/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ExternalTexture.h"
#include "Embedder.h"
#include "TextureRegistry.h"

#include <QImage>
#include <QMutex>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#include <utility>

using namespace KDAB;

namespace {
/// Someone else's texture
struct SharedTexture
{
    ~SharedTexture()
    {
        if (released)
            released();
    }

    GLuint id = 0;
    QSize size;
    GLsync fence = nullptr;
    std::function<void()> released;
};
}

struct ExternalTexture::State
{
    bool provide(FlutterOpenGLTexture &);

    // Only one of them is set
    QMutex mutex;
    QImage newImage; // Not uploaded yet
    std::shared_ptr<SharedTexture> sharedTexture;
    bool isNewFrame = false;
    std::function<void()> frameShown;

    UploadedTexture uploadedTexture; // Only for the raster thread
};

bool ExternalTexture::State::provide(FlutterOpenGLTexture &texture)
{
    QImage image;
    std::shared_ptr<SharedTexture> shared;
    std::function<void()> frameShown;
    {
        const QMutexLocker locker(&mutex);
        image = std::exchange(newImage, {});
        shared = sharedTexture;
        if (std::exchange(isNewFrame, false))
            frameShown = this->frameShown;
        if (shared) {
            if (GLsync fence = std::exchange(shared->fence, nullptr)) {
                auto gl = QOpenGLContext::currentContext()->extraFunctions();
                gl->glWaitSync(fence, 0, GL_TIMEOUT_IGNORED);
                gl->glDeleteSync(fence);
            }
        }
    }

    if (frameShown)
        frameShown();

    if (shared) {
        texture.target = GL_TEXTURE_2D;
        texture.name = shared->id;
        texture.format = GL_RGBA8;
        texture.width = size_t(shared->size.width());
        texture.height = size_t(shared->size.height());
        texture.user_data = new std::shared_ptr<SharedTexture>(shared);
        texture.destruction_callback = [](void *data) {
            delete static_cast<std::shared_ptr<SharedTexture> *>(data);
        };
        return true;
    }

    if (!image.isNull())
        uploadedTexture.upload(image.constBits(), image.size(), int(image.bytesPerLine()));
    return uploadedTexture.describe(texture);
}

ExternalTexture::ExternalTexture(Embedder &embedder)
    : m_registry(embedder.textureRegistry())
    , m_state(std::make_shared<State>())
    , m_id(m_registry->add([state = m_state](QSize, FlutterOpenGLTexture &texture) {
        return state->provide(texture);
    }))
{
}

ExternalTexture::~ExternalTexture()
{
    m_registry->remove(m_id);
}

int64_t ExternalTexture::id() const
{
    return m_id;
}

void ExternalTexture::setFrameShownCallback(std::function<void()> callback)
{
    const QMutexLocker locker(&m_state->mutex);
    m_state->frameShown = std::move(callback);
}

void ExternalTexture::setImage(const QImage &image)
{
    if (image.isNull())
        return;

    // Opaque images skip premultiplying
    QImage converted = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_RGBA8888_Premultiplied
                                                                     : QImage::Format_RGBX8888);
    if (converted.bytesPerLine() % 4)
        converted = converted.copy(); // GL's row length is in pixels

    std::shared_ptr<SharedTexture> previous; // Released without the mutex locked
    {
        const QMutexLocker locker(&m_state->mutex);
        m_state->newImage = std::move(converted);
        m_state->isNewFrame = true;
        previous = std::exchange(m_state->sharedTexture, nullptr);
    }
    m_registry->markFrameAvailable(m_id);
}

void ExternalTexture::setTexture(GLuint texture, QSize size, std::function<void()> released)
{
    auto context = QOpenGLContext::currentContext();
    if (!context || !QOpenGLContext::areSharing(context, QOpenGLContext::globalShareContext())) {
        qWarning("ExternalTexture: the current context must share with QOpenGLContext::globalShareContext()");
        if (released)
            released();
        return;
    }

    auto shared = std::make_shared<SharedTexture>();
    shared->id = texture;
    shared->size = size;
    shared->released = std::move(released);
    shared->fence = context->extraFunctions()->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    context->functions()->glFlush(); // Otherwise Flutter could wait forever

    {
        const QMutexLocker locker(&m_state->mutex);
        m_state->newImage = {};
        std::swap(m_state->sharedTexture, shared);
        m_state->isNewFrame = true;
    }

    // Never shown
    if (shared && shared->fence)
        context->extraFunctions()->glDeleteSync(std::exchange(shared->fence, nullptr));
    m_registry->markFrameAvailable(m_id);
}
