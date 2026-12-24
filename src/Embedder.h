/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2024 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QMutex>
#include <QObject>
#include <QVector>

#include <functional>
#include <memory>

#include <embedder.h>
#include "3rdparty/flutter/glfw_shell.h"
#include "PlatformView.h"

class QOpenGLContext;
class QSurfaceFormat;
class QOffscreenSurface;

#ifdef Q_OS_LINUX
// TODO: Don't link to GL directly
#define QT_EMBEDDER_LINKS_TO_GL

#define QT_EMBEDDER_GL
#endif

using FlutterDesktopMessengerReferenceOwner =
    std::unique_ptr<FlutterDesktopMessenger,
                    decltype(&FlutterDesktopMessengerRelease)>;

namespace flutter {
class BinaryMessenger;
class TextureRegistrar;
}

struct FlutterDesktopTextureRegistrar;

namespace KDAB {
class FlutterWindow;
class OffscreenTarget;
class PlatformChannel;
class PlatformViews;
class PointerInput;
class QuitHandler;
class TextInput;
class TextureRegistry;
class Embedder
{
public:
    enum class Feature {
        None,
        MultiWindow = 1,
        GLES = 4, /// Explicitly request GLES instead of the default
        GL = 8, /// Explicitly request GL instead of the default
        Metal = 16, /// Metal. Only available on macOS
        Vulkan = 32,
        Impeller = 64,
        Embedded = 128, /// The windows start hidden, to be shown by a FlutterWidget
        Offscreen = 256 /// The views are rendered to textures, to be shown by a FlutterItem
    };
    Q_DECLARE_FLAGS(Features, Feature)

    explicit Embedder(Features = {});
    ~Embedder();
    bool runFlutter(int argc, char **argv, const std::string &project_path, const std::string &icudtl_path);

    _FlutterEngine *engine() const;

    /// Returns the 1st view
    FlutterWindow &mainWindow() const;

    /// Returns the window having said id, nullptr otherwise
    FlutterWindow *windowForId(FlutterViewId) const;

    /// Returns the OpenGL context
    QOpenGLContext *glContext() const;

    /// Returns the OpenGL context for async texture uploads, nullptr if not supported
    QOpenGLContext *textureGlContext() const;

    /// The surface associated with textureGlContext() const;
    QOffscreenSurface *offscreenSurfaceForTextureUploads() const;

    /// Adds a new window
    FlutterWindow *addWindow();

    /// Prints OpenGL format, for debug purposes
    void dumpGLInfo(bool printExtensions = false);

    /// Returns whether this embedder supports multi-window
    bool isMultiWindowMode() const;

    /// Returns whether the views are rendered to textures instead of windows
    bool isOffscreen() const;

    /// Returns whether one of the views has the keyboard focus
    bool isFocused() const;

    //// Returns whether this embedder is running GLES instead of GL
    bool isGLES() const;

    /// Our desired surface format
    QSurfaceFormat surfaceFormat() const;
    static QSurfaceFormat surfaceFormat(Features);

    flutter::BinaryMessenger *binaryMessenger() const;

    /// For code written against Flutter's C++ API. ExternalTexture is simpler, and also supports GL textures.
    flutter::TextureRegistrar *textureRegistrar() const;

    std::shared_ptr<TextureRegistry> textureRegistry() const;

    /// Makes a view available to Flutter's AndroidView widget, which works on all platforms with this embedder.
    /// For QML use QmlPlatformView::registerType().
    void registerViewType(const std::string &viewType, PlatformViewFactory);

private:
    friend class FlutterWindow;
    friend class PlatformViews;
    friend class PointerInput;
    friend class QuitHandler;
    friend class TextInput;

    /// The current time for Flutter's events, in microseconds
    static size_t timestamp();

    /// Returns whether the close event should be accepted
    bool closeWindow(FlutterWindow &);
    /// Returns whether the app was asked, in which case the window closes later, if the app agrees
    bool confirmClose(FlutterWindow &);
    /// Asks the app if it's fine to exit, or waits for the reply if it's already being asked.
    /// Returns false if the app isn't ready to be asked, in which case the callback isn't called.
    bool confirmExit(std::function<void(bool allowed)>);
    void removeView(FlutterWindow &);
    void releaseWindow(FlutterWindow &);
    void destroyWindow(FlutterWindow *);
    void destroyOffscreenTarget(std::unique_ptr<OffscreenTarget>);
    void shutdown();
    void updateLifecycleState();
    void createGLContexts();

    QOpenGLContext *m_glContext = nullptr;
    QOpenGLContext *m_textureGlContext = nullptr;
    QOffscreenSurface *m_offscreenSurface = nullptr;
    QOffscreenSurface *m_fallbackSurface = nullptr; // For the raster thread, while a window has no surface
    _FlutterEngine *m_flutterEngine = nullptr;
    FlutterCompositor m_flutterCompositor;
    QVector<FlutterWindow *> m_windows;
    FlutterViewId m_nextWindowId = 0; // Flutter always renders to view 0
    mutable QMutex m_windowsMutex; // windowForId() is called from the raster thread

    std::shared_ptr<TextureRegistry> m_textureRegistry;
    std::unique_ptr<FlutterDesktopTextureRegistrar> m_desktopTextureRegistrar;
    std::unique_ptr<flutter::TextureRegistrar> m_textureRegistrar;
    std::unique_ptr<TextInput> m_textInput;
    std::unique_ptr<PointerInput> m_pointerInput;
    std::unique_ptr<PlatformChannel> m_platformChannel;
    std::unique_ptr<PlatformViews> m_platformViews;
    QByteArray m_lifecycleState;
    QList<std::function<void(bool)>> m_exitCallbacks;
    bool m_closeConfirmed = false;
    QObject m_taskContext; // Drops the pending engine tasks when destroyed

    Features m_features = {};

public:
    FlutterDesktopEngineState m_state;
};
}
