/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include <QtFlutterEmbedder/Embedder.h>
#include <QtFlutterEmbedder/ExternalTexture.h>
#include <QtFlutterEmbedder/FlutterWindow.h>
#ifdef USE_QUICK
#include <QtFlutterEmbedder/FlutterItem.h>
#include <QQuickWindow>
#else
#include <QtFlutterEmbedder/FlutterWidget.h>
#endif

#include <flutter/method_channel.h>
#include <flutter/standard_method_codec.h>

#include <QApplication>
#include <QImage>
#include <QTimer>

#include <dlfcn.h>

using namespace KDAB;

/// Runs button_app. Returns 0 once it says that it's shown.
int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QSurfaceFormat::setDefaultFormat(Embedder::surfaceFormat({}));
    QApplication app(argc, argv);

    if (!dlsym(RTLD_DEFAULT, "QtEmbedderMapToNativeWindow"))
        qFatal("Dart won't find QtEmbedderMapToNativeWindow");

#ifdef USE_QUICK
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    Embedder embedder(Embedder::Feature::Offscreen);
#else
    Embedder embedder(Embedder::Feature::Embedded);
#endif

    ExternalTexture texture(embedder);
    texture.setImage(QImage(10, 10, QImage::Format_RGBA8888_Premultiplied));

    flutter::MethodChannel<> channel(embedder.binaryMessenger(), "qtembedder.kdab.com/buttonTest",
                                     &flutter::StandardMethodCodec::GetInstance());
    channel.SetMethodCallHandler([](const flutter::MethodCall<> &call, std::unique_ptr<flutter::MethodResult<>> result) {
        result->Success();
        if (call.method_name() == "ready")
            QCoreApplication::exit(0);
    });

    const QString icuPath = QCoreApplication::applicationDirPath() + "/../share/icudtl.dat";
    if (!embedder.runFlutter(1, argv, argv[1], icuPath.toStdString()))
        return 1;

#ifdef USE_QUICK
    QQuickWindow window;
    FlutterItem item(window.contentItem());
    item.setFlutterWindow(&embedder.mainWindow());
    item.setSize(QSizeF(400, 400));
#else
    FlutterWidget window(embedder.mainWindow());
#endif
    window.resize(400, 400);
    window.show();

    QTimer::singleShot(20000, &app, [] {
        qWarning("Flutter didn't start");
        QCoreApplication::exit(1);
    });
    return QApplication::exec();
}
