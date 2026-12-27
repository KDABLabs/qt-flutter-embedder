/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QDialog>
#include <QScreen>

using namespace KDAB;

/// What can go wrong when Dart runs in Qt's main thread. Also run with SEPARATE_UI_THREAD.
class TestThreading : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run({}));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    void init()
    {
        m_app.resetClicks();
    }

    // API-011
    // WIN-002
    void continuousResize()
    {
        window().resize(300, 200);
        QTRY_COMPARE(m_app.viewSize(0), QSize(300, 200) * window().devicePixelRatio());
        m_app.waitForFrame();

        // Like when the user drags the border, each comes before Flutter drew the previous one
        for (int i = 1; i <= 100; ++i) {
            window().resize(300 + 4 * i, 200 + 3 * i);
            QCoreApplication::processEvents();
        }

        QTRY_COMPARE(m_app.viewSize(0), QSize(700, 500) * window().devicePixelRatio());
        m_app.waitForFrame();

        // Black if the last frame was for a smaller window
        QTRY_VERIFY(qGray(cornerPixel()) > 200);
    }

    // API-011
    // API-001
    void modalDialog()
    {
        bool flutterRan = false;
        QDialog dialog;
        m_app.onClicked = [&] {
            // Inside the engine task that delivers Dart's message
            QTimer::singleShot(0, &dialog, [&] {
                const QSize size = window().size() + QSize(50, 50);
                window().resize(size);
                flutterRan = QTest::qWaitFor([&] { return m_app.viewSize(0) == size * window().devicePixelRatio(); });
                m_app.waitForFrame();
                dialog.accept();
            });
            QCOMPARE(dialog.exec(), QDialog::Accepted);
        };
        const auto cleanup = qScopeGuard([this] { m_app.onClicked = nullptr; });

        clickButton();
        QTRY_VERIFY(!dialog.isVisible());
        QVERIFY(flutterRan);

        m_app.onClicked = nullptr;
        clickButton();
        QTRY_COMPARE(m_app.clicks(0), 2);
    }

    // API-011
    void slowDartCode()
    {
        ButtonApp app;
        QVERIFY(app.run(Embedder::Feature::SeparateUiThread));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);

        int ticks = 0;
        QTimer timer;
        timer.callOnTimeout([&ticks] { ++ticks; });
        timer.start(10);
        QVERIFY(!app.invokeAndWait("sleep", {}, 1000).isUndefined());
        QVERIFY2(ticks > 20, qPrintable(QString::number(ticks)));
    }

private:
    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    void clickButton()
    {
        const int clicks = m_app.clicks(0);
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), clicks + 1);
    }

    QRgb cornerPixel() const
    {
        const QImage image = window().screen()->grabWindow(window().winId()).toImage();
        return image.pixel(image.width() - 2, image.height() - 2);
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestThreading>(argc, argv);
}

#include "tst_threading.moc"
