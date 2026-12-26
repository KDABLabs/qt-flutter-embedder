/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"
#include "ExternalTexture.h"

#include <flutter/texture_registrar.h>

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QPixmap>
#include <QScreen>
#include <QThread>

#include <atomic>

using namespace KDAB;
using Feature = Embedder::Feature;

/// The tests share one engine, except for the ones about rendering and lifetime
class TestTexture : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Feature::MultiWindow));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    /// Most tests use the same colors, so the texture of the previous one can't stay
    void init()
    {
        const QColor background("#fef7ff");
        m_app.showTexture(0);
        QTRY_COMPARE(shown(window()), Colors(background, background));
    }

    void image_data()
    {
        QTest::addColumn<Embedder::Features>("features");

        QTest::newRow("gl") << Embedder::Features(Feature::GL);
        QTest::newRow("gles") << Embedder::Features(Feature::GLES);
        QTest::newRow("gl-multiwindow") << (Embedder::Features(Feature::GL) | Feature::MultiWindow);
        QTest::newRow("impeller-gl") << (Embedder::Features(Feature::GL) | Feature::Impeller);
        QTest::newRow("impeller-gles") << (Embedder::Features(Feature::GLES) | Feature::Impeller);
    }

    // RENDER-007
    void image()
    {
        QFETCH(Embedder::Features, features);

        ButtonApp app;
        QVERIFY(app.run(features));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        FlutterWindow &window = app.embedder().mainWindow();

        ExternalTexture texture(app.embedder());
        app.showTexture(texture.id());
        texture.setImage(twoColors(Qt::green, Qt::blue));
        QTRY_COMPARE(shown(window), Colors(Qt::green, Qt::blue));

        // Same size, then a different one
        texture.setImage(twoColors(Qt::yellow, Qt::red));
        QTRY_COMPARE(shown(window), Colors(Qt::yellow, Qt::red));
        texture.setImage(twoColors(Qt::cyan, Qt::magenta, { 31, 50 }));
        QTRY_COMPARE(shown(window), Colors(Qt::cyan, Qt::magenta));

        // The state of Flutter's own rendering is intact
        QCOMPARE(pixel(window, { 32, window.height() / 2 }), QColor(Qt::red));
    }

    void imageFormats_data()
    {
        QTest::addColumn<QImage::Format>("format");

        QTest::newRow("RGBA8888_Premultiplied") << QImage::Format_RGBA8888_Premultiplied;
        QTest::newRow("RGBX8888") << QImage::Format_RGBX8888;
        QTest::newRow("RGB32") << QImage::Format_RGB32;
        QTest::newRow("ARGB32") << QImage::Format_ARGB32;
        QTest::newRow("RGB888") << QImage::Format_RGB888;
    }

    // RENDER-007
    void imageFormats()
    {
        QFETCH(QImage::Format, format);

        ExternalTexture texture(m_app.embedder());
        m_app.showTexture(texture.id());
        texture.setImage(twoColors(Qt::green, Qt::blue, { 33, 20 }).convertToFormat(format));
        QTRY_COMPARE(shown(window()), Colors(Qt::green, Qt::blue));
    }

    // RENDER-007
    void imageWithPadding()
    {
        // Each row has more bytes than its pixels need
        const QImage big = twoColors(Qt::green, Qt::blue, { 100, 40 }).convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        const QImage left(big.constBits(), 40, 40, big.bytesPerLine(), big.format());

        ExternalTexture texture(m_app.embedder());
        m_app.showTexture(texture.id());
        texture.setImage(left);
        QTRY_COMPARE(shown(window()), Colors(Qt::green, Qt::blue));
    }

    // RENDER-007
    void translucentImage()
    {
        QImage image(64, 64, QImage::Format_ARGB32);
        ExternalTexture texture(m_app.embedder());
        m_app.showTexture(texture.id());

        image.fill(Qt::black);
        texture.setImage(image);
        QTRY_COMPARE(shown(window()).first, QColor(Qt::black));

        // On top of the light background
        image.fill(QColor(0, 0, 0, 128));
        texture.setImage(image);
        QTRY_VERIFY(qAbs(shown(window()).first.green() - 124) < 5);
    }

    // RENDER-007
    void framesFromAnotherThread()
    {
        ExternalTexture texture(m_app.embedder());
        m_app.showTexture(texture.id());

        std::unique_ptr<QThread> thread(QThread::create([&texture] {
            for (int i = 0; i < 100; ++i) {
                texture.setImage(twoColors(QColor(i, 0, 0), QColor(0, i, 0)));
                QThread::msleep(2);
            }
            texture.setImage(twoColors(Qt::green, Qt::blue));
        }));
        thread->start();
        QTRY_VERIFY(thread->isFinished());
        QTRY_COMPARE(shown(window()), Colors(Qt::green, Qt::blue));
    }

    // RENDER-007
    void glTexture()
    {
        QOffscreenSurface surface;
        surface.create();
        QOpenGLContext context;
        context.setShareContext(QOpenGLContext::globalShareContext());
        QVERIFY(context.create() && context.makeCurrent(&surface));

        std::atomic<int> firstReleased = 0;
        std::atomic<int> secondReleased = 0;
        QOpenGLFramebufferObject first(64, 64);
        QOpenGLFramebufferObject second(64, 64);
        {
            ExternalTexture texture(m_app.embedder());
            m_app.showTexture(texture.id());

            renderTwoColors(context, first, Qt::green, Qt::blue);
            texture.setTexture(first.texture(), first.size(), [&firstReleased] { ++firstReleased; });
            QTRY_COMPARE(shown(window()), Colors(Qt::green, Qt::blue));
            QCOMPARE(firstReleased, 0);

            renderTwoColors(context, second, Qt::yellow, Qt::red);
            texture.setTexture(second.texture(), second.size(), [&secondReleased] { ++secondReleased; });
            QTRY_COMPARE(shown(window()), Colors(Qt::yellow, Qt::red));
            QTRY_COMPARE(firstReleased, 1);

            texture.setImage(twoColors(Qt::cyan, Qt::magenta));
            QTRY_COMPARE(shown(window()), Colors(Qt::cyan, Qt::magenta));
            QTRY_COMPARE(secondReleased, 1);

            texture.setTexture(first.texture(), first.size(), [&firstReleased] { ++firstReleased; });
            QTRY_COMPARE(shown(window()), Colors(Qt::green, Qt::blue));
        }
        m_app.showTexture(0);
        QTRY_COMPARE(firstReleased, 2);
        QCOMPARE(secondReleased, 1);
    }

    // RENDER-007
    void glTextureFromAnUnrelatedContext()
    {
        QOffscreenSurface surface;
        surface.create();
        QOpenGLContext context;
        QVERIFY(context.create() && context.makeCurrent(&surface));

        ExternalTexture texture(m_app.embedder());
        bool released = false;
        QTest::ignoreMessage(QtWarningMsg, "ExternalTexture: the current context must share with QOpenGLContext::globalShareContext()");
        texture.setTexture(1, { 1, 1 }, [&released] { released = true; });
        QVERIFY(released);
    }

    // RENDER-007
    void textureRegistrar()
    {
        QImage image = twoColors(Qt::green, Qt::blue).convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        std::atomic<int> released = 0;
        FlutterDesktopPixelBuffer buffer = {
            .buffer = image.constBits(),
            .width = size_t(image.width()),
            .height = size_t(image.height()),
            .release_callback = [](void *context) { ++*static_cast<std::atomic<int> *>(context); },
            .release_context = &released
        };
        flutter::TextureVariant variant = flutter::PixelBufferTexture([&buffer](size_t, size_t) { return &buffer; });

        flutter::TextureRegistrar *registrar = m_app.embedder().textureRegistrar();
        const int64_t id = registrar->RegisterTexture(&variant);
        QVERIFY(id > 0);
        m_app.showTexture(id);
        QVERIFY(registrar->MarkTextureFrameAvailable(id));
        QTRY_COMPARE(shown(window()), Colors(Qt::green, Qt::blue));
        QVERIFY(released > 0);

        std::atomic<bool> unregistered = false;
        registrar->UnregisterTexture(id, [&unregistered] { unregistered = true; });
        QTRY_VERIFY(unregistered);

        flutter::TextureVariant gpuSurface = flutter::GpuSurfaceTexture(kFlutterDesktopGpuSurfaceTypeNone, [](size_t, size_t) { return nullptr; });
        QTest::ignoreMessage(QtWarningMsg, "TextureRegistry: GPU surface textures only exist on Windows, use ExternalTexture::setTexture()");
        QCOMPARE(registrar->RegisterTexture(&gpuSurface), -1);
    }

    // RENDER-007
    void severalTexturesAndViews()
    {
        FlutterWindow *secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(secondary->id()), 10000);

        ExternalTexture first(m_app.embedder());
        ExternalTexture second(m_app.embedder());
        first.setImage(twoColors(Qt::green, Qt::blue));
        second.setImage(twoColors(Qt::yellow, Qt::red));

        m_app.showTexture(first.id());
        QTRY_COMPARE(shown(*secondary), Colors(Qt::green, Qt::blue));
        m_app.showTexture(second.id());
        QTRY_COMPARE(shown(*secondary), Colors(Qt::yellow, Qt::red));

        secondary->close();
        QTRY_COMPARE(shown(window()), Colors(Qt::yellow, Qt::red));
    }

    // RENDER-007
    void createdBeforeTheEngine()
    {
        Embedder unused; // Never runs an engine
        ExternalTexture other(unused);
        other.setImage(twoColors(Qt::green, Qt::blue));

        ButtonApp app;
        std::unique_ptr<ExternalTexture> texture;
        app.beforeRun = [&](Embedder &embedder) {
            texture = std::make_unique<ExternalTexture>(embedder);
            texture->setImage(twoColors(Qt::green, Qt::blue));
        };
        QVERIFY(app.run({}));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        app.showTexture(texture->id());
        QTRY_COMPARE(shown(app.embedder().mainWindow()), Colors(Qt::green, Qt::blue));
    }

    // RENDER-007
    void outlivesTheEmbedder()
    {
        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run({}));
        QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);
        ExternalTexture texture(app->embedder());
        app->showTexture(texture.id());
        texture.setImage(twoColors(Qt::green, Qt::blue));
        QTRY_COMPARE(shown(app->embedder().mainWindow()), Colors(Qt::green, Qt::blue));

        app.reset();
        texture.setImage(twoColors(Qt::yellow, Qt::red));
        QTest::qWait(50);
    }

private:
    using Colors = std::pair<QColor, QColor>; // Top and bottom

    static QImage twoColors(QColor top, QColor bottom, QSize size = { 64, 64 })
    {
        QImage image(size, QImage::Format_RGB32);
        image.fill(bottom);
        for (int y = 0; y < size.height() / 2; ++y) {
            for (int x = 0; x < size.width(); ++x)
                image.setPixelColor(x, y, top);
        }
        return image;
    }

    static void renderTwoColors(QOpenGLContext &context, QOpenGLFramebufferObject &target, QColor top, QColor bottom)
    {
        auto gl = context.functions();
        target.bind();
        gl->glEnable(GL_SCISSOR_TEST);
        // The first row is the top one
        gl->glScissor(0, 0, target.width(), target.height() / 2);
        gl->glClearColor(top.redF(), top.greenF(), top.blueF(), 1);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        gl->glScissor(0, target.height() / 2, target.width(), target.height() / 2);
        gl->glClearColor(bottom.redF(), bottom.greenF(), bottom.blueF(), 1);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        gl->glDisable(GL_SCISSOR_TEST);
        target.release();
    }

    static QColor pixel(FlutterWindow &window, QPoint pos)
    {
        const QImage image = window.screen()->grabWindow(window.winId()).toImage();
        return image.pixelColor((QPointF(pos) * window.devicePixelRatio()).toPoint());
    }

    static Colors shown(FlutterWindow &window)
    {
        const QPoint center(window.width() - 32, window.height() / 2);
        return { pixel(window, center - QPoint(0, 20)), pixel(window, center + QPoint(0, 20)) };
    }

    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestTexture>(argc, argv);
}

#include "tst_texture.moc"
