/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QRasterWindow>

using namespace KDAB;
using Field = ButtonApp::Field;

/// The tests share one engine and start with the main window active
class TestLifecycle : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Embedder::Feature::MultiWindow));
        window().requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&window()));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
        QTRY_COMPARE(m_app.lifecycle().value(m_app.lifecycle().size() - 1), "resumed");
    }

    void init()
    {
        QTest::qWait(50);
        m_app.resetLifecycle();
        m_app.resetClicks();
    }

    // DESK-003
    void anotherWindowActive()
    {
        QVERIFY(ButtonApp::focusField(window(), Field::Single));

        QRasterWindow other;
        other.show();
        QVERIFY(QTest::qWaitForWindowExposed(&other));
        other.requestActivate();
        QTRY_COMPARE(m_app.lifecycle(), QStringList({ "inactive" }));
        QTRY_VERIFY(!ButtonApp::hasTextFocus(window()));

        window().requestActivate();
        QTRY_COMPARE(m_app.lifecycle(), QStringList({ "inactive", "resumed" }));
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
    }

    // DESK-003
    void minimize()
    {
        window().showMinimized();
        QTRY_COMPARE(m_app.lifecycle(), QStringList({ "inactive", "hidden" }));

        window().showNormal();
        window().requestActivate();
        QTRY_COMPARE(m_app.lifecycle().last(), "resumed");

        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);
    }

    // DESK-003
    void severalWindows()
    {
        FlutterWindow *secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(secondary->id()) && QGuiApplication::focusWindow() == secondary, 10000);
        window().requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&window()));

        // One of them was always active
        QTest::qWait(100);
        QCOMPARE(m_app.lifecycle(), QStringList());

        window().hide();
        QTest::qWait(100);
        QVERIFY(!m_app.lifecycle().contains("hidden"));

        secondary->hide();
        QTRY_VERIFY(m_app.lifecycle().contains("hidden"));

        // Nothing is rendered while hidden, it has to start again
        secondary->show();
        QTRY_VERIFY(m_app.lifecycle().last() != "hidden");
        ButtonApp::click(*secondary, ButtonApp::center(*secondary));
        QTRY_COMPARE(m_app.clicks(secondary->id()), 1);
    }

private:
    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestLifecycle>(argc, argv);
}

#include "tst_lifecycle.moc"
