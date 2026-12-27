/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "Embedder.h"
#include "FlutterWindow.h"
#include "InputQueue.h"
#include "OffscreenTarget.h"
#include "PlatformChannel.h"
#include "PointerInput.h"
#include "QuitHandler.h"
#include "TextInput.h"
#include "TextureRegistry.h"
#include "3rdparty/flutter/glfw_shell.h"

#include <QOpenGLContext>
#include <QGuiApplication>
#include <QThread>
#include <QDebug>
#include <QLoggingCategory>
#include <QColorSpace>
#include <QOffscreenSurface>
#include <QPointer>
#include <QScopedValueRollback>
#include <QSemaphore>
#include <QTimer>

#include <iostream>
#include <filesystem>
#include <utility>

#ifdef Q_OS_LINUX
// TODO: Don't link to GL directly
#define QT_EMBEDDER_LINKS_TO_GL
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#endif

// from flutter engine repo
#include "binary_messenger_impl.h"
#include "flutter_messenger.h"
#include "texture_registrar_impl.h"

Q_LOGGING_CATEGORY(qtembedder, "qtembedder", QtWarningMsg)

using namespace KDAB;
namespace fs = std::filesystem;

namespace {
/// Has the id and not the window, as the engine sometimes keeps drawing a view after removing it
struct ViewSurface
{
    Embedder *embedder;
    FlutterViewId viewId;
};
}

static bool isAOT()
{
#ifdef FLUTTER_AOT
    return true;
#endif
    return false;
}

Embedder::Embedder(Features features)
    : m_features(features)
    , m_state(std::make_unique<FlutterDesktopEngineState>())
{
    auto window = new FlutterWindow(*this);
    window->resize(1000, 1000);
    if (!(features & (Features(Feature::Embedded) | Feature::Offscreen)))
        window->show();
    m_mainWindow = window;
    m_windows << window;

    m_state->messenger = FlutterDesktopMessengerReferenceOwner(
        FlutterDesktopMessengerAddRef(new FlutterDesktopMessenger()),
        &FlutterDesktopMessengerRelease);

    m_state->messenger->SetEngine(m_state.get());
    m_state->message_dispatcher = std::make_unique<flutter::IncomingMessageDispatcher>(
        m_state->messenger.get());

    m_state->binaryMessenger = new flutter::BinaryMessengerImpl(m_state->messenger.get());
    m_textureRegistry = std::make_shared<TextureRegistry>();
    m_desktopTextureRegistrar = std::make_unique<FlutterDesktopTextureRegistrar>(m_textureRegistry);
    m_textureRegistrar = std::make_unique<flutter::TextureRegistrarImpl>(m_desktopTextureRegistrar.get());
    m_inputQueue = std::make_unique<InputQueue>();
    m_textInput = std::make_unique<TextInput>(*this);
    m_pointerInput = std::make_unique<PointerInput>(*this);
    m_platformChannel = std::make_unique<PlatformChannel>(*this);

    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, &m_taskContext, [this] {
        updateLifecycleState();
    });
    QuitHandler::instance().addEmbedder(*this);
}

Embedder::~Embedder()
{
    QuitHandler::instance().removeEmbedder(*this);
    if (m_flutterEngine)
        shutdown();
    m_state->messenger->SetEngine(nullptr);

    qDeleteAll(m_windows);
    delete m_textureGlContext;
    delete m_glContext;
    delete m_offscreenSurface;
    delete m_fallbackSurface;
}

size_t Embedder::timestamp()
{
    // The engine clock is in nanoseconds
    return size_t(FlutterEngineGetCurrentTime() / 1000);
}

_FlutterEngine *Embedder::engine() const
{
    return m_flutterEngine;
}

FlutterWindow &Embedder::mainWindow() const
{
    return *m_mainWindow;
}

bool Embedder::runFlutter(int argc, char **argv, const std::string &project_path, const std::string &icudtl_path)
{
    if (!fs::exists(project_path)) {
        std::cerr << "Project not found: " << project_path << "\n";
        std::abort();
    }

    if (!fs::exists(icudtl_path)) {
        std::cerr << "icudtl not found: " << icudtl_path << "\n";
        std::abort();
    }

    createGLContexts();

    FlutterRendererConfig config = {};
    config.type = kOpenGL;
    config.open_gl.struct_size = sizeof(config.open_gl);
    config.open_gl.make_current = [](void *userdata) -> bool {
        qCInfo(qtembedder) << "make_current:";

        auto embedder = reinterpret_cast<Embedder *>(userdata);
        const bool isFirstCall = !embedder->glContext()->thread();
        if (isFirstCall)
            embedder->glContext()->moveToThread(QThread::currentThread());

        const bool result = embedder->mainWindow().makeCurrent();
        if (!result)
            qCWarning(qtembedder) << "Failed to make context current; thread=" << QThread::currentThreadId() << "; currentContext=" << QOpenGLContext::currentContext();

        if (isFirstCall) {
            // only dump noisy debug once
            embedder->dumpGLInfo(/*printExtensions=*/true);
        }

        return result;
    };

    config.open_gl.clear_current = [](void *) -> bool {
        qCInfo(qtembedder) << "clear_current:";
        QOpenGLContext::currentContext()->doneCurrent();
        return true;
    };

    config.open_gl.present_with_info = [](void *userdata, const FlutterPresentInfo *) -> bool {
        qCInfo(qtembedder) << "present_with_info:";

        auto embedder = reinterpret_cast<Embedder *>(userdata);
        Q_ASSERT(!embedder->isMultiWindowMode());

        embedder->mainWindow().swapBuffers();
        return true;
    };

    if (isOffscreen()) {
        config.open_gl.fbo_with_frame_info_callback = [](void *userdata, const FlutterFrameInfo *info) -> uint32_t {
            auto embedder = reinterpret_cast<Embedder *>(userdata);
            return embedder->mainWindow().offscreenTarget()->framebuffer(QSize(int(info->size.width), int(info->size.height)));
        };
    } else {
        config.open_gl.fbo_callback = [](void *) -> uint32_t {
            qCInfo(qtembedder) << "fbo_callback:";
            return 0;
        };
    }

    config.open_gl.gl_proc_resolver = [](void *userdata, const char *name) -> void * {
        auto embedder = reinterpret_cast<Embedder *>(userdata);

        auto currentContext = QOpenGLContext::currentContext();
        if (!currentContext) {
            qCWarning(qtembedder) << "gl_proc_resolver: gl context is null. name=" << name;
            return nullptr;
        }

        return reinterpret_cast<void *>(currentContext->getProcAddress(name));
    };

    config.open_gl.gl_external_texture_frame_callback = [](void *userdata, int64_t id, size_t width, size_t height,
                                                           FlutterOpenGLTexture *texture) {
        *texture = {};
        return reinterpret_cast<Embedder *>(userdata)->m_textureRegistry->provide(id, QSize(int(width), int(height)), *texture);
    };

    if (m_textureGlContext) {
        config.open_gl.make_resource_current = [](void *userdata) {
            qCInfo(qtembedder) << "make_resource_current: thread=" << QThread::currentThreadId();

            auto embedder = reinterpret_cast<Embedder *>(userdata);
            auto context = embedder->textureGlContext();
            if (!context->thread())
                context->moveToThread(QThread::currentThread());

            const bool result = context->makeCurrent(embedder->offscreenSurfaceForTextureUploads());
            if (!result)
                qCWarning(qtembedder) << "Failed to make the resource context current; thread=" << QThread::currentThreadId();

            return result;
        };
    }
#ifdef Q_OS_MACOS
    const std::string assets_path = project_path + "/build/macos/Build/Products/Debug/App.framework/Resources/flutter_assets";
#else
    // This directory is generated by `flutter build bundle`. Used both in AOT and JIT mode
    const std::string assets_path = project_path + "/build/flutter_assets";
#endif

    if (!fs::exists(assets_path)) {
        std::cerr << "assets_path not found: " << assets_path << "\n";
        std::abort();
    }

    FlutterEngineAOTData aot_data = nullptr;
    if (isAOT()) {
        // flutter build linux --release , for AOT mode
        const std::string aot_elf = project_path + "/build/linux/x64/release/bundle/lib/libapp.so";
        std::cout << "embedder: Using aot_elf=" << aot_elf << std::endl;

        const FlutterEngineAOTDataSource source = { .type = kFlutterEngineAOTDataSourceTypeElfPath, .elf_path = aot_elf.c_str() };
        auto res = FlutterEngineCreateAOTData(&source, &aot_data);
        if (res != kSuccess || !aot_data) {
            std::cerr << "Could not prepare AOT data result=" << int(res) << "\n";
            return false;
        }
    }

    m_flutterCompositor = {};
    // In multiwindow mode we need a compositor
    if (isMultiWindowMode()) {
        m_flutterCompositor.struct_size = sizeof(m_flutterCompositor);
        m_flutterCompositor.user_data = this;
        m_flutterCompositor.present_view_callback = [](const FlutterPresentViewInfo *info) {
            qCInfo(qtembedder) << "compositor.present_view_callback: view=" << info->view_id;
            auto embedder = reinterpret_cast<Embedder *>(info->user_data);
            const QMutexLocker locker(&embedder->m_windowsMutex);
            if (auto window = embedder->windowForId(info->view_id))
                window->swapBuffers();
            return true;
        };

        m_flutterCompositor.collect_backing_store_callback = [](const FlutterBackingStore *, void *) {
            qCInfo(qtembedder) << "compositor.collect_backing_store_callback:";
            return true;
        };

        m_flutterCompositor.create_backing_store_callback = [](const FlutterBackingStoreConfig *config,
                                                               FlutterBackingStore *backing_store_out,
                                                               void *user_data) {
            qCInfo(qtembedder) << "create_backing_store: view=" << config->view_id << "; size=" << config->size.width
                               << "x" << config->size.height;

            auto embedder = reinterpret_cast<Embedder *>(user_data);
            const QMutexLocker locker(&embedder->m_windowsMutex);
            auto window = embedder->windowForId(config->view_id);
            if (!window)
                return false;

            if (auto target = window->offscreenTarget()) {
                backing_store_out->struct_size = sizeof(FlutterBackingStore);
                backing_store_out->type = kFlutterBackingStoreTypeOpenGL;
                backing_store_out->user_data = nullptr;
                backing_store_out->open_gl.type = kFlutterOpenGLTargetTypeFramebuffer;
                backing_store_out->open_gl.framebuffer = {
                    .target = GL_RGBA8,
                    .name = target->framebuffer(QSize(int(config->size.width), int(config->size.height))),
                    .user_data = nullptr,
                    .destruction_callback = [](void *) {},
                };
                return true;
            }

            FlutterOpenGLSurface glSurface = {};
            glSurface.struct_size = sizeof(FlutterOpenGLSurface);
            glSurface.user_data = new ViewSurface { embedder, config->view_id };
            glSurface.format = GL_RGBA8;
            glSurface.make_current_callback = [](void *user_data, bool *state_changed) {
                *state_changed = false;
                const auto [embedder, viewId] = *static_cast<ViewSurface *>(user_data);
                qCInfo(qtembedder) << "glSurface.make_current_callback id=" << viewId;

                const QMutexLocker locker(&embedder->m_windowsMutex);
                auto window = embedder->windowForId(viewId);
                const bool result = window ? window->makeCurrent() : embedder->glContext()->makeCurrent(embedder->m_fallbackSurface);
                if (!result) {
                    qCWarning(qtembedder) << "Failed to make context current for window" << viewId;
                    return false;
                }

                return true;
            };

            glSurface.clear_current_callback = [](void *user_data, bool *state_changed) {
                *state_changed = false;
                // TODO: Clear color
                qCInfo(qtembedder) << "glSurface.clear_current_callback id=" << static_cast<ViewSurface *>(user_data)->viewId;
                return true;
            };

            glSurface.destruction_callback = [](void *user_data) {
                qCInfo(qtembedder) << "glSurface.destruction_callback";
                delete static_cast<ViewSurface *>(user_data);
            };

            FlutterOpenGLBackingStore glStore;
            glStore.type = kFlutterOpenGLTargetTypeSurface;
            glStore.surface = glSurface;

            backing_store_out->struct_size = sizeof(FlutterBackingStore);
            backing_store_out->type = kFlutterBackingStoreTypeOpenGL;
            backing_store_out->user_data = nullptr;
            // backing_store_out->did_update TODO
            backing_store_out->open_gl = glStore;

            return true;
        };

        m_flutterCompositor.avoid_backing_store_cache = false;
    }

    FlutterPlatformMessageCallback platMessageCallback = [](const FlutterPlatformMessage *message,
                                                            void *user_data) {
        qCDebug(qtembedder()) << "platMessageCallback channel=" << message->channel << "; size=" << message->message_size;
        auto embedder = reinterpret_cast<Embedder *>(user_data);
        Q_UNUSED(embedder);

        FlutterDesktopMessage dmessage = ConvertToDesktopMessage(*message);
        embedder->m_state->message_dispatcher->HandleMessage(dmessage, [] { }, [] { });
    };

    FlutterChannelUpdateCallback channelUpdateCallback = [](const FlutterChannelUpdate * /* channel update */,
                                                            void *user_data) {
        // TODO
        auto embedder = reinterpret_cast<Embedder *>(user_data);
        Q_UNUSED(embedder);
        // qWarning() << "channelUpdateCallback";
    };

    FlutterViewFocusChangeRequestCallback viewFocusCallback = [](const FlutterViewFocusChangeRequest *request, void *user_data) {
        if (request->state != kFocused)
            return;

        auto embedder = reinterpret_cast<Embedder *>(user_data);
        const auto handleRequest = [embedder, viewId = request->view_id, direction = request->direction] {
            if (auto window = embedder->windowForId(viewId))
                window->handleFocusRequest(direction);
        };

        // Queued, as Flutter ignores focus events sent while it's still making the request
        QMetaObject::invokeMethod(&embedder->m_taskContext, handleRequest, Qt::QueuedConnection);
    };

    FlutterTaskRunnerDescription platformTaskRunner = {};
    platformTaskRunner.struct_size = sizeof(FlutterTaskRunnerDescription);
    platformTaskRunner.user_data = this;

    platformTaskRunner.runs_task_on_current_thread_callback = [](void *) {
        // Return whether we're on the platform thread
        return qApp->thread() == QThread::currentThread();
    };

    platformTaskRunner.post_task_callback = [](FlutterTask task,
                                               uint64_t nanos,
                                               void *user_data) {
        const uint64_t cur = FlutterEngineGetCurrentTime();
        const std::chrono::nanoseconds delay(nanos > cur ? (nanos - cur) : 0);
        auto embedder = reinterpret_cast<Embedder *>(user_data);

        // Schedule for the main thread. The engine can abort if a task runs too early, which coarse timers do.
        QTimer::singleShot(delay, Qt::PreciseTimer, &embedder->m_taskContext, [embedder, task] {
            embedder->runTask(task);
        });
    };

    platformTaskRunner.identifier = 0;

    FlutterCustomTaskRunners customTaskRunners = {};
    customTaskRunners.struct_size = sizeof(FlutterCustomTaskRunners);
    customTaskRunners.platform_task_runner = &platformTaskRunner;
    if (!(m_features & Feature::SeparateUiThread))
        customTaskRunners.ui_task_runner = &platformTaskRunner;

    FlutterProjectArgs args = {
        .struct_size = sizeof(FlutterProjectArgs),
        .assets_path = assets_path.c_str(),
        .icu_data_path = icudtl_path.c_str(),
        .command_line_argc = argc,
        .command_line_argv = argv,
        .platform_message_callback = platMessageCallback,
        .custom_task_runners = &customTaskRunners,
        .compositor = isMultiWindowMode() ? &m_flutterCompositor : nullptr,
        .aot_data = aot_data,
        .dart_entrypoint_argc = argc,
        .dart_entrypoint_argv = argv,
        .channel_update_callback = channelUpdateCallback,
        .view_focus_change_request_callback = viewFocusCallback,
        .engine_id = reinterpret_cast<int64_t>(this)
    };

    FlutterEngineResult result =
        FlutterEngineRun(FLUTTER_ENGINE_VERSION, &config,
                         &args, this, &m_flutterEngine);

    m_state->flutter_engine = m_flutterEngine;


    if (result != kSuccess) {
        qCWarning(qtembedder) << "Could not run the flutter engine.";
        return false;
    }

    m_textureRegistry->setEngine(m_flutterEngine);
    updateLifecycleState();
    mainWindow().sendSizeMetrics(mainWindow().size());
    return true;
}

void Embedder::createGLContexts()
{
    Q_ASSERT(!m_glContext);

    m_glContext = new QOpenGLContext();
    m_glContext->setFormat(surfaceFormat());
    m_glContext->setObjectName("m_glContext");
    // For ExternalTexture::setTexture(). It's also the one QtQuick shares with.
    auto shareContext = QOpenGLContext::globalShareContext();
    if (!shareContext && isOffscreen())
        qFatal("Feature::Offscreen needs Qt::AA_ShareOpenGLContexts");
    m_glContext->setShareContext(shareContext);
    if (!m_glContext->create())
        qFatal("Could not create opengl context");

    m_fallbackSurface = new QOffscreenSurface();
    m_fallbackSurface->setFormat(m_glContext->format());
    m_fallbackSurface->create();

    m_textureGlContext = new QOpenGLContext();
    m_textureGlContext->setFormat(surfaceFormat());
    m_textureGlContext->setShareContext(m_glContext);
    m_textureGlContext->setObjectName("m_textureGlContext");

    // create() succeeds even if it couldn't share
    if (m_textureGlContext->create() && QOpenGLContext::areSharing(m_glContext, m_textureGlContext)) {
        m_offscreenSurface = new QOffscreenSurface();
        m_offscreenSurface->setFormat(m_textureGlContext->format());
        m_offscreenSurface->create();

        // Each is adopted by the engine thread that uses it
        m_textureGlContext->moveToThread(nullptr);
    } else {
        qCWarning(qtembedder) << "Could not create a shared GL context, textures will be uploaded in the raster thread";
        delete m_textureGlContext;
        m_textureGlContext = nullptr;
    }

    m_glContext->moveToThread(nullptr);
}

QSurfaceFormat Embedder::surfaceFormat() const
{
    return Embedder::surfaceFormat(m_features);
}

/** static*/
QSurfaceFormat Embedder::surfaceFormat(Features features)
{
    QSurfaceFormat fmt;
    fmt.setDepthBufferSize(8);
    fmt.setStencilBufferSize(8);
    fmt.setAlphaBufferSize(8);
    fmt.setSamples(8);

    // stuff we probably don't need:
    // fmt.setColorSpace(QColorSpace::SRgb);
    // fmt.setProfile(QSurfaceFormat::CoreProfile);

    if (features & Feature::GLES)
        fmt.setRenderableType(QSurfaceFormat::OpenGLES);
    else if (features & Feature::GL)
        fmt.setRenderableType(QSurfaceFormat::OpenGL);
    else
        fmt.setRenderableType(QSurfaceFormat::OpenGL); // TODO: vulkan uses QSurfaceFormat ?
    return fmt;
}

QOpenGLContext *Embedder::glContext() const
{
    return m_glContext;
}

QOpenGLContext *Embedder::textureGlContext() const
{
    return m_textureGlContext;
}

QOffscreenSurface *Embedder::offscreenSurfaceForTextureUploads() const
{
    return m_offscreenSurface;
}

FlutterWindow *Embedder::addWindow()
{
    auto window = new FlutterWindow(*this);
    window->resize(600, 600);

    FlutterWindowMetricsEvent metrics = {};
    metrics.struct_size = sizeof(metrics);
    metrics.height = size_t(window->height() * window->devicePixelRatio());
    metrics.width = size_t(window->width() * window->devicePixelRatio());
    metrics.left = 0;
    metrics.top = 0;
    metrics.pixel_ratio = window->devicePixelRatio();
    metrics.view_id = window->id();

    FlutterAddViewInfo info;
    info.struct_size = sizeof(info);
    info.view_id = window->id();
    info.user_data = window;
    info.view_metrics = &metrics;


    info.add_view_callback = [](const FlutterAddViewResult *result) {
        qCInfo(qtembedder) << "Embedder::addWindow: added=" << result->added;
        if (result->added) {
            auto window = reinterpret_cast<FlutterWindow *>(result->user_data);

            const auto show = [window] {
                if (!(window->m_embedder.m_features & (Features(Feature::Embedded) | Feature::Offscreen)))
                    window->show();
            };

            // Not before addWindow() returns, and in the main thread
            QMetaObject::invokeMethod(window, show, Qt::QueuedConnection);

        } else {
            qCWarning(qtembedder) << "Embedder: Could not add view!";
        }
    };

    // The raster thread can need it before FlutterEngineAddView() returns
    {
        QMutexLocker locker(&m_windowsMutex);
        m_windows << window;
    }

    auto result = FlutterEngineAddView(m_flutterEngine, &info);
    if (result != kSuccess) {
        qCWarning(qtembedder) << "Embedder: Error adding view";
        destroyWindow(window);
        return nullptr;
    }
    window->setTitle(QString("Window #%1").arg(m_windows.size()));

    return window;
}

bool Embedder::closeWindow(FlutterWindow &window)
{
    // Refusing any would cancel the quit
    if (!m_flutterEngine || QuitHandler::instance().isQuitting())
        return true;

    if (window.m_closed)
        return false;

    const bool isLast = std::all_of(m_windows.cbegin(), m_windows.cend(), [&window](auto w) {
        return w == &window || w->m_closed;
    });

    if (isLast && confirmClose(window))
        return false;

    window.m_closed = true;
    if (isLast) {
        m_shutdownPending = m_runningTasks > 0;
        if (!m_shutdownPending)
            shutdown();
        return true;
    }

    // Not accepting the close, as that destroys the surface while Flutter still renders to it
    window.hide();

    // The implicit view can't be removed
    if (window.id() != 0)
        removeView(window);

    return false;
}

bool Embedder::confirmClose(FlutterWindow &window)
{
    if (m_closeConfirmed)
        return false;

    return confirmExit([this, window = QPointer(&window)](bool allowed) {
        if (!allowed || !window)
            return;

        const QScopedValueRollback confirmed(m_closeConfirmed, true);
        window->close();
    });
}

bool Embedder::confirmExit(std::function<void(bool)> callback)
{
    if (m_exitCallbacks.isEmpty()) {
        const bool asked = m_platformChannel->requestExit([this](const QString &response) {
            // Queued, as the engine can't be shut down from one of its tasks
            QMetaObject::invokeMethod(&m_taskContext, [this, allowed = response != "cancel"] {
                const auto callbacks = std::exchange(m_exitCallbacks, {});
                for (const auto &callback : callbacks)
                    callback(allowed);
            }, Qt::QueuedConnection);
        });
        if (!asked)
            return false;
    }

    m_exitCallbacks << std::move(callback);
    return true;
}

void Embedder::removeView(FlutterWindow &window)
{
    FlutterRemoveViewInfo info = {};
    info.struct_size = sizeof(info);
    info.view_id = window.id();
    info.user_data = &window;
    info.remove_view_callback = [](const FlutterRemoveViewResult *result) {
        auto window = reinterpret_cast<FlutterWindow *>(result->user_data);
        if (!result->removed) {
            qCWarning(qtembedder) << "Embedder: Could not remove view";
            return;
        }

        // re-thread
        QMetaObject::invokeMethod(window, [window] {
            window->m_embedder.destroyWindow(window);
        }, Qt::QueuedConnection);
    };

    if (FlutterEngineRemoveView(m_flutterEngine, &info) != kSuccess)
        qCWarning(qtembedder) << "Embedder: Error removing view";
}

void Embedder::releaseWindow(FlutterWindow &window)
{
    // The implicit view can't be removed
    if (!m_flutterEngine || window.id() == 0 || window.m_closed)
        return;

    window.m_closed = true;
    removeView(window);
}

void Embedder::destroyWindow(FlutterWindow *window)
{
    {
        QMutexLocker locker(&m_windowsMutex);
        m_windows.removeOne(window);
    }
    delete window;
}

void Embedder::destroyOffscreenTarget(std::unique_ptr<OffscreenTarget> target)
{
    // Without an engine, what's left goes away with the GL context
    if (!m_flutterEngine)
        return;

    struct Task
    {
        std::unique_ptr<OffscreenTarget> target;
        QOpenGLContext *context;
        QOffscreenSurface *surface;
    };
    auto task = new Task { std::move(target), m_glContext, m_fallbackSurface };
    const auto result = FlutterEnginePostRenderThreadTask(m_flutterEngine, [](void *data) {
        const std::unique_ptr<Task> task(reinterpret_cast<Task *>(data));
        task->context->makeCurrent(task->surface);
        task->target.reset();
    }, task);
    if (result != kSuccess)
        delete task;
}

void Embedder::runTask(const FlutterTask &task)
{
    if (!m_flutterEngine)
        return;

    ++m_runningTasks;
    const auto result = FlutterEngineRunTask(m_flutterEngine, &task);
    --m_runningTasks;

    if (result == kSuccess) {
        qCDebug(qtembedder) << "Ran task";
    } else {
        qCWarning(qtembedder) << "Failed to run task: " << result;
    }

    if (m_shutdownPending && m_runningTasks == 0)
        shutdown();
}

void Embedder::runMicrotasks()
{
    if (m_features & Feature::SeparateUiThread)
        return;

    // The UI thread's callback comes before the platform's, and the microtasks run in between
    const auto resumeInput = [](FlutterNativeThreadType type, void *queue) {
        if (type == kFlutterNativeThreadTypePlatform)
            static_cast<InputQueue *>(queue)->resume();
    };

    m_inputQueue->hold();
    if (FlutterEnginePostCallbackOnAllNativeThreads(m_flutterEngine, resumeInput, m_inputQueue.get()) != kSuccess)
        m_inputQueue->resume();
}

void Embedder::shutdown()
{
    {
        // First, as replies to Dart can come from any thread
        const std::scoped_lock lock(m_state->messenger->GetMutex());
        m_state->flutter_engine = nullptr;
    }
    FlutterEngineShutdown(m_flutterEngine);
    m_flutterEngine = nullptr;
    m_shutdownPending = false;
    m_textureRegistry->setEngine(nullptr);
    m_inputQueue->clear();
}

/// It's one state for all windows
void Embedder::updateLifecycleState()
{
    if (!m_flutterEngine)
        return;

    const bool visible = std::any_of(m_windows.cbegin(), m_windows.cend(), [](auto w) {
        return w->isViewShown();
    });

    const QByteArray state = !visible ? "AppLifecycleState.hidden"
        : isFocused()                 ? "AppLifecycleState.resumed"
                                      : "AppLifecycleState.inactive";
    if (state == m_lifecycleState)
        return;

    m_lifecycleState = state;
    binaryMessenger()->Send("flutter/lifecycle", reinterpret_cast<const uint8_t *>(state.constData()), size_t(state.size()));
}

FlutterWindow *Embedder::windowForId(FlutterViewId id) const
{
    auto it = std::find_if(m_windows.cbegin(), m_windows.cend(), [id](auto w) {
        return w->id() == id;
    });

    if (it == m_windows.cend())
        return nullptr;

    return *it;
}

#define GL_CHARPTR(X) ( const char * )glGetString(X)

void Embedder::dumpGLInfo(bool printExtensions)
{
#ifdef QT_EMBEDDER_LINKS_TO_GL
    Q_ASSERT(m_glContext);
    qCInfo(qtembedder) << "\n\ndumpGLInfo: START";
    qCInfo(qtembedder) << "format=" << m_glContext->format()
                       << "\nGL_VERSION=" << GL_CHARPTR(GL_VERSION)
                       << "\nGL_RENDERER" << GL_CHARPTR(GL_RENDERER)
                       << "\nGL_VENDOR" << GL_CHARPTR(GL_VENDOR)
                       << "\nGL_SHADING_LANGUAGE_VERSION" << GL_CHARPTR(GL_SHADING_LANGUAGE_VERSION)
                       << "\n";

    if (printExtensions) {
        int extensionCnt = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &extensionCnt);

        Q_ASSERT(eglGetCurrentDisplay() != EGL_NO_DISPLAY);

        QStringList extensionList;
        extensionList.reserve(extensionCnt);
        for (int i = 0; i < extensionCnt; ++i)
            extensionList.append(( const char * )glGetStringi(GL_EXTENSIONS, i));

        qCInfo(qtembedder) << extensionList.join("; ");
        qCInfo(qtembedder) << "\ndumpGLInfo: END\n";
    }
#endif
}

bool Embedder::isMultiWindowMode() const
{
    return m_features & Feature::MultiWindow;
}

bool Embedder::isOffscreen() const
{
    return m_features & Feature::Offscreen;
}

bool Embedder::isFocused() const
{
    return std::any_of(m_windows.cbegin(), m_windows.cend(), [](auto w) {
        return w->isViewFocused();
    });
}

bool Embedder::isGLES() const
{
    return m_features & Feature::GLES;
}

std::shared_ptr<TextureRegistry> Embedder::textureRegistry() const
{
    return m_textureRegistry;
}

flutter::TextureRegistrar *Embedder::textureRegistrar() const
{
    return m_textureRegistrar.get();
}

flutter::BinaryMessenger *Embedder::binaryMessenger() const
{
    return m_state->binaryMessenger;
}

QtEmbedderWindowPosition QtEmbedderMapToNativeWindow(int64_t engineId, int64_t viewId, double x, double y)
{
    struct Call
    {
        QSemaphore done;
        QtEmbedderWindowPosition position = {};
    };

    const auto embedder = reinterpret_cast<Embedder *>(engineId);
    const auto call = std::make_shared<Call>();
    const auto map = [embedder, call, viewId, x, y] {
        if (const auto window = embedder->windowForId(viewId))
            call->position = window->mapToNativeWindow({ x, y });
        call->done.release();
    };

    if (QThread::isMainThread())
        map();
    else
        QMetaObject::invokeMethod(&embedder->m_taskContext, map, Qt::QueuedConnection);

    // Without a limit it would hang if the main thread is in FlutterEngineShutdown(), which waits for Dart's
    if (!call->done.tryAcquire(1, std::chrono::seconds(1)))
        return {};
    return call->position;
}
