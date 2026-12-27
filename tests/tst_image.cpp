/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QOpenGLContext>
#include <QPixmap>
#include <QScreen>

using namespace KDAB;
using Feature = Embedder::Feature;

namespace KDAB {
struct TestAccess
{
    static QOpenGLContext *glContext(const Embedder &embedder) { return embedder.glContext(); }
    static QOpenGLContext *textureGlContext(const Embedder &embedder) { return embedder.textureGlContext(); }
};
}

class TestImage : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testImage_data()
    {
        QTest::addColumn<Embedder::Features>("features");
        QTest::addColumn<bool>("gles");

        QTest::newRow("gl") << Embedder::Features(Feature::GL) << false;
        QTest::newRow("gles") << Embedder::Features(Feature::GLES) << true;
        QTest::newRow("gl-multiwindow") << (Embedder::Features(Feature::GL) | Feature::MultiWindow) << false;
        QTest::newRow("impeller-gl") << (Embedder::Features(Feature::GL) | Feature::Impeller) << false;
        QTest::newRow("impeller-gles") << (Embedder::Features(Feature::GLES) | Feature::Impeller) << true;
    }

    // RENDER-002
    // RENDER-003
    // RENDER-004
    // RENDER-008
    // INFRA-009
    void testImage()
    {
        QFETCH(Embedder::Features, features);
        QFETCH(bool, gles);

        ButtonApp app;
        QVERIFY(app.run(features));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);

        QCOMPARE(TestAccess::glContext(app.embedder())->isOpenGLES(), gles);

        QImage red(32, 32, QImage::Format_RGB32);
        red.fill(Qt::red);
        QTRY_COMPARE(grabImage(app.embedder().mainWindow()), red);
        QVERIFY(TestAccess::textureGlContext(app.embedder()));
    }

private:
    /// The middle of the image button_app shows on the left
    static QImage grabImage(FlutterWindow &window)
    {
        const qreal dpr = window.devicePixelRatio();
        QImage image = window.screen()->grabWindow(window.winId()).toImage().convertToFormat(QImage::Format_RGB32);
        image.setDevicePixelRatio(1);
        const QPoint center(qRound(32 * dpr), qRound(window.height() * dpr / 2));
        return image.copy(QRect(center - QPoint(16, 16), QSize(32, 32)));
    }
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestImage>(argc, argv);
}

#include "tst_image.moc"
