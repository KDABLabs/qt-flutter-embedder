/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

using namespace KDAB;

/// Uses QGuiApplication, which closes the Flutter windows when quitting. QApplication only closes widgets.
class TestQuit : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QGuiApplication::setQuitOnLastWindowClosed(false);
    }

    void init()
    {
        m_app = std::make_unique<ButtonApp>();
        QVERIFY(m_app->run(Embedder::Feature::MultiWindow));
        QTRY_VERIFY_WITH_TIMEOUT(m_app->isReady(0), 30000);
    }

    void cleanup()
    {
        m_app.reset();
    }

    // DESK-001
    void oneWindow()
    {
        quitLater();
        QEXPECT_FAIL("", "The close is refused, which cancels the quit", Abort);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app->exitRequests(), 1);
    }

    // DESK-001
    void severalWindows()
    {
        QVERIFY(addWindow());
        QVERIFY(addWindow());

        quitLater();
        QEXPECT_FAIL("", "The close is refused, which cancels the quit", Abort);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app->exitRequests(), 1);
    }

    // DESK-001
    void mainWindowClosed()
    {
        QVERIFY(addWindow());
        window().close();
        QVERIFY(!window().isVisible());

        quitLater();
        QEXPECT_FAIL("", "The close is refused, which cancels the quit", Abort);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app->exitRequests(), 1);
    }

    // DESK-001
    void vetoed()
    {
        FlutterWindow *secondary = addWindow();
        QVERIFY(secondary);
        m_app->setAllowExit(false);

        quitLater();
        quitLater();
        QCOMPARE(execApp(), s_stillRunning);
        QEXPECT_FAIL("", "The app is not asked", Abort);
        QCOMPARE(m_app->exitRequests(), 1);
        QVERIFY(window().isVisible());
        QVERIFY(secondary->isVisible());
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app->clicks(0), 1);

        m_app->setAllowExit(true);
        quitLater();
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app->exitRequests(), 2);
    }

    // DESK-001
    void whileClosingTheLastWindow()
    {
        QTimer::singleShot(0, &window(), &QWindow::close);
        quitLater();
        QEXPECT_FAIL("", "The close is refused, which cancels the quit", Abort);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app->exitRequests(), 1);
    }

    // DESK-001
    void severalEmbedders()
    {
        ButtonApp other;
        QVERIFY(other.run({}));
        QTRY_VERIFY_WITH_TIMEOUT(other.isReady(0), 30000);
        other.setAllowExit(false);

        quitLater();
        QCOMPARE(execApp(), s_stillRunning);
        QCOMPARE(m_app->exitRequests(), 1);
        QEXPECT_FAIL("", "The app is not asked", Abort);
        QCOMPARE(other.exitRequests(), 1);

        other.setAllowExit(true);
        quitLater();
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app->exitRequests(), 2);
        QCOMPARE(other.exitRequests(), 2);
    }

    // DESK-001
    void embedderDestroyedWhileAsking()
    {
        quitLater();
        QTimer::singleShot(0, this, [this] { m_app.reset(); });
        QEXPECT_FAIL("", "The close is refused, which cancels the quit", Abort);
        QCOMPARE(execApp(), 0);
    }

private:
    static void quitLater()
    {
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    }

    FlutterWindow &window() const
    {
        return m_app->embedder().mainWindow();
    }

    FlutterWindow *addWindow()
    {
        FlutterWindow *window = m_app->embedder().addWindow();
        const bool ready = window && QTest::qWaitFor([&] { return m_app->isReady(window->id()); }, 10000);
        return ready ? window : nullptr;
    }

    std::unique_ptr<ButtonApp> m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestQuit, QGuiApplication>(argc, argv);
}

#include "tst_quit.moc"
