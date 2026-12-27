/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QPointer>

using namespace KDAB;

/// The tests share one engine and depend on their order
class TestCloseWindow : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Embedder::Feature::MultiWindow));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    // WIN-003
    // WIN-004
    void closingSecondaryWindow()
    {
        QPointer<FlutterWindow> secondary = addWindow();
        QVERIFY(secondary);
        const FlutterViewId id = secondary->id();

        secondary->close();

        clickAndVerify(m_app.embedder().mainWindow());
        QTRY_VERIFY(!secondary);
        QVERIFY(!m_app.embedder().windowForId(id));
    }

    // WIN-004
    void closingWithQueuedFrames()
    {
        QPointer<FlutterWindow> secondary = addWindow();
        QVERIFY(secondary);

        m_app.withQueuedFrames([&secondary] { secondary->close(); });

        QTRY_VERIFY(!secondary);
        m_app.redrawLastFrames();
        clickAndVerify(m_app.embedder().mainWindow());
    }

    // WIN-004
    void closingMainWindow()
    {
        FlutterWindow *secondary = addWindow();
        QVERIFY(secondary);
        FlutterWindow &main = m_app.embedder().mainWindow();

        main.close();

        QVERIFY(!main.isVisible());
        clickAndVerify(*secondary);
    }

    // WIN-005
    void closingLastWindow()
    {
        FlutterWindow *last = m_app.embedder().windowForId(m_lastId);
        QVERIFY(last);

        last->close();

        QTRY_VERIFY(!m_app.embedder().engine());
    }

    // WIN-005
    void closingInsideAPlatformMessage()
    {
        ButtonApp app;
        QVERIFY(app.run({}));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        FlutterWindow &window = app.embedder().mainWindow();

        // Like a handler that shows a dialog
        bool closed = false;
        bool hadEngine = false;
        app.onClicked = [&] {
            window.close();
            closed = QTest::qWaitFor([&window] { return !window.isVisible(); });
            hadEngine = app.embedder().engine();
        };
        ButtonApp::click(window, ButtonApp::center(window));

        QTRY_VERIFY(closed);
        QEXPECT_FAIL("", "The engine is shut down from one of its tasks", Continue);
        QVERIFY(hadEngine);
        QTRY_VERIFY(!app.embedder().engine());
    }

private:
    FlutterWindow *addWindow()
    {
        FlutterWindow *window = m_app.embedder().addWindow();
        if (!window || !QTest::qWaitFor([&] { return window->isVisible() && m_app.isReady(window->id()); }, 10000))
            return nullptr;

        m_lastId = window->id();
        return window;
    }

    void clickAndVerify(FlutterWindow &window)
    {
        m_app.resetClicks();
        ButtonApp::click(window, ButtonApp::center(window));
        QTRY_COMPARE(m_app.clicks(window.id()), 1);
    }

    ButtonApp m_app;
    FlutterViewId m_lastId = 0;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestCloseWindow>(argc, argv);
}

#include "tst_closewindow.moc"
