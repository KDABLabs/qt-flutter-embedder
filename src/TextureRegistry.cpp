/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "TextureRegistry.h"

#include <QCoreApplication>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <private/qopenglcontext_p.h>

#include <utility>

using namespace KDAB;

UploadedTexture::~UploadedTexture()
{
    if (m_guard)
        m_guard->free();
}

void UploadedTexture::upload(const void *pixels, QSize size, int bytesPerLine)
{
    auto context = QOpenGLContext::currentContext();
    QOpenGLExtraFunctions &gl = *context->extraFunctions();

    // Impeller and Skia don't expect their state to change
    GLint texture = 0;
    GLint unpackBuffer = 0;
    GLint alignment = 0;
    GLint rowLength = 0;
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
    gl.glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    gl.glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rowLength);

    gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.glPixelStorei(GL_UNPACK_ROW_LENGTH, bytesPerLine / 4);

    if (!m_guard) {
        GLuint id = 0;
        gl.glGenTextures(1, &id);
        m_guard = new QOpenGLSharedResourceGuard(context, id, [](QOpenGLFunctions *functions, GLuint id) {
            functions->glDeleteTextures(1, &id);
        });
    }

    gl.glBindTexture(GL_TEXTURE_2D, m_guard->id());
    if (size == m_size) {
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size.width(), size.height(), GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    } else {
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_size = size;
    }

    gl.glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, GLuint(unpackBuffer));
    gl.glBindTexture(GL_TEXTURE_2D, GLuint(texture));
}

bool UploadedTexture::describe(FlutterOpenGLTexture &texture) const
{
    if (!m_guard)
        return false;

    texture.target = GL_TEXTURE_2D;
    texture.name = m_guard->id();
    texture.format = GL_RGBA8;
    texture.width = size_t(m_size.width());
    texture.height = size_t(m_size.height());
    return true;
}

void TextureRegistry::setEngine(_FlutterEngine *engine)
{
    m_engine = engine;
    if (!engine)
        return;

    const QMutexLocker locker(&m_mutex);
    for (auto it = m_providers.keyBegin(); it != m_providers.keyEnd(); ++it) {
        FlutterEngineRegisterExternalTexture(engine, *it);
        FlutterEngineMarkExternalTextureFrameAvailable(engine, *it);
    }
}

int64_t TextureRegistry::add(Provider provider)
{
    const int64_t id = ++m_lastId;
    {
        const QMutexLocker locker(&m_mutex);
        m_providers.insert(id, std::make_shared<Provider>(std::move(provider)));
    }

    runInGuiThread([id](TextureRegistry &self) {
        // Registering again, if setEngine() did it meanwhile, only replaces it
        if (self.m_engine)
            FlutterEngineRegisterExternalTexture(self.m_engine, id);
    });
    return id;
}

void TextureRegistry::remove(int64_t id, std::function<void()> callback)
{
    runInGuiThread([id, callback = std::move(callback)](TextureRegistry &self) {
        const auto finish = [registry = self.shared_from_this(), id, callback] {
            registry->forget(id);
            if (callback)
                callback();
        };

        if (self.m_engine) {
            // The raster thread can still be using it
            FlutterEngineUnregisterExternalTexture(self.m_engine, id);
            auto task = new std::function<void()>(finish);
            const auto result = FlutterEnginePostRenderThreadTask(self.m_engine, [](void *data) {
                const std::unique_ptr<std::function<void()>> task(static_cast<std::function<void()> *>(data));
                (*task)();
            }, task);
            if (result == kSuccess)
                return;
            delete task;
        }
        finish();
    });
}

void TextureRegistry::markFrameAvailable(int64_t id)
{
    runInGuiThread([id](TextureRegistry &self) {
        if (self.m_engine)
            FlutterEngineMarkExternalTextureFrameAvailable(self.m_engine, id);
    });
}

bool TextureRegistry::provide(int64_t id, QSize displaySize, FlutterOpenGLTexture &texture) const
{
    std::shared_ptr<Provider> provider;
    {
        const QMutexLocker locker(&m_mutex);
        provider = m_providers.value(id);
    }
    return provider && (*provider)(displaySize, texture);
}

/// The debug engine aborts if it's called from other threads
void TextureRegistry::runInGuiThread(std::function<void(TextureRegistry &)> function)
{
    QMetaObject::invokeMethod(qApp, [self = shared_from_this(), function = std::move(function)] {
        function(*self);
    });
}

void TextureRegistry::forget(int64_t id)
{
    std::shared_ptr<Provider> provider; // Destroyed without the mutex locked, as it runs other people's code
    const QMutexLocker locker(&m_mutex);
    provider = m_providers.take(id);
}

// For flutter::TextureRegistrar

int64_t FlutterDesktopTextureRegistrarRegisterExternalTexture(FlutterDesktopTextureRegistrarRef registrar,
                                                              const FlutterDesktopTextureInfo *info)
{
    if (info->type != kFlutterDesktopPixelBufferTexture) {
        qWarning("TextureRegistry: GPU surface textures only exist on Windows, use ExternalTexture::setTexture()");
        return -1;
    }

    return registrar->registry->add([config = info->pixel_buffer_config,
                                     uploaded = std::make_shared<UploadedTexture>()](QSize displaySize, FlutterOpenGLTexture &texture) {
        const FlutterDesktopPixelBuffer *buffer =
            config.callback(size_t(displaySize.width()), size_t(displaySize.height()), config.user_data);
        if (!buffer)
            return false;

        if (buffer->buffer && buffer->width && buffer->height)
            uploaded->upload(buffer->buffer, QSize(int(buffer->width), int(buffer->height)), int(buffer->width) * 4);
        if (buffer->release_callback)
            buffer->release_callback(buffer->release_context);
        return uploaded->describe(texture);
    });
}

void FlutterDesktopTextureRegistrarUnregisterExternalTexture(FlutterDesktopTextureRegistrarRef registrar, int64_t id,
                                                             void (*callback)(void *), void *userData)
{
    std::function<void()> finished;
    if (callback)
        finished = [callback, userData] { callback(userData); };
    registrar->registry->remove(id, std::move(finished));
}

bool FlutterDesktopTextureRegistrarMarkExternalTextureFrameAvailable(FlutterDesktopTextureRegistrarRef registrar, int64_t id)
{
    registrar->registry->markFrameAvailable(id);
    return true;
}
