/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

using namespace KDAB;
using Field = ButtonApp::Field;

/// The tests share one engine
class TestViewFocus : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Embedder::Feature::MultiWindow));
        // Before the views exist, so its event is lost
        window().requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&window()));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    // WIN-008
    void focusedBeforeReady()
    {
        QTRY_VERIFY(m_app.viewFocus().contains("0 focused forward"));
    }

    // WIN-008
    void switchingWindows()
    {
        QVERIFY(ButtonApp::focusField(window(), Field::Single));
        type(window(), "a");
        QTRY_COMPARE(m_app.text(Field::Single).text, "a");

        FlutterWindow *secondary = addWindow();
        QVERIFY(secondary);
        const QString id = QString::number(secondary->id());

        window().requestActivate();
        QTRY_COMPARE(lastViewFocus(), "0 focused undefined");
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
        m_app.resetViewFocus();

        secondary->requestActivate();
        QTRY_COMPARE(m_app.viewFocus(), QStringList({ "0 unfocused undefined", id + " focused undefined" }));
        QTRY_VERIFY(!ButtonApp::hasTextFocus(window()));

        // The text field gets it back
        m_app.resetViewFocus();
        window().requestActivate();
        QTRY_COMPARE(m_app.viewFocus(), QStringList({ id + " unfocused undefined", "0 focused undefined" }));
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
        type(window(), "b");
        QTRY_VERIFY(m_app.text(Field::Single).text.contains('b'));
    }

    // INPUT-007
    // WIN-008
    void keyRightAfterSwitching()
    {
        FlutterWindow *secondary = addWindow();
        QVERIFY(secondary);
        QVERIFY(ButtonApp::focusField(*secondary, Field::Single));
        type(*secondary, "cd");
        QTRY_COMPARE(m_app.text(Field::Single, secondary->id()).text, "cd");

        window().requestActivate();
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
        type(window(), "z");
        QTRY_VERIFY(m_app.text(Field::Single).text.contains('z'));
        const QString text = m_app.text(Field::Single).text;

        // Without going through the event loop in between, as if Qt was busy
        QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(secondary);
        const ButtonApp::NativeKey backspace { Qt::Key_Backspace, 0x16, 0xff08, "\b" };
        ButtonApp::sendKey(*secondary, QEvent::KeyPress, backspace);
        ButtonApp::sendKey(*secondary, QEvent::KeyRelease, backspace);

        // Flutter selects all the text when the field gets the focus
        QTRY_COMPARE(m_app.text(Field::Single, secondary->id()).text, "");
        QCOMPARE(m_app.text(Field::Single).text, text);
        secondary->requestActivate();
    }

    // WIN-008
    void requestedByFlutter()
    {
        FlutterWindow *secondary = addWindow();
        QVERIFY(secondary);
        window().requestActivate();
        QTRY_COMPARE(lastViewFocus(), "0 focused undefined");

        // There's no window manager to activate it when clicked
        QVERIFY(ButtonApp::focusField(*secondary, Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), secondary);
        QVERIFY(ButtonApp::hasTextFocus(*secondary));
    }

    void direction_data()
    {
        QTest::addColumn<Qt::FocusReason>("reason");
        QTest::addColumn<QString>("direction");

        QTest::newRow("tab") << Qt::TabFocusReason << "forward";
        QTest::newRow("backtab") << Qt::BacktabFocusReason << "backward";
        QTest::newRow("other") << Qt::OtherFocusReason << "undefined";
    }

    // WIN-008
    void direction()
    {
        QFETCH(Qt::FocusReason, reason);
        QFETCH(QString, direction);

        m_app.resetViewFocus();
        QFocusEvent ev(QEvent::FocusIn, reason);
        QCoreApplication::sendEvent(&window(), &ev);
        QTRY_VERIFY(m_app.viewFocus().contains("0 focused " + direction));
    }

private:
    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    FlutterWindow *addWindow()
    {
        FlutterWindow *window = m_app.embedder().addWindow();
        if (!window)
            return nullptr;

        // Flutter focuses the first route of a new view, which activates the window
        const QString focused = QString::number(window->id()) + " focused";
        if (!QTest::qWaitFor([&] { return m_app.isReady(window->id()) && lastViewFocus().startsWith(focused); }, 10000))
            return nullptr;
        return window;
    }

    QString lastViewFocus() const
    {
        const QStringList events = m_app.viewFocus();
        return events.isEmpty() ? QString() : events.last();
    }

    static void type(QWindow &window, const QString &text)
    {
        QInputMethodEvent ev;
        ev.setCommitString(text);
        QCoreApplication::sendEvent(&window, &ev);
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestViewFocus>(argc, argv);
}

#include "tst_viewfocus.moc"
