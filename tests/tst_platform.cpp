/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"
#include "XBell.h"

#include <QClipboard>
#include <QJsonObject>
#include <QMimeData>

using namespace KDAB;

static const char s_platform[] = "flutter/platform";

/// The tests share one engine, the last one shuts it down
class TestPlatform : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run({}));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    // DESK-001
    void title()
    {
        QTRY_COMPARE(window().title(), "Button App");

        setTitle("Olá");
        QCOMPARE(window().title(), "Olá");

        setTitle({});
        QCOMPARE(window().title(), "Olá");
    }

    // DESK-001
    void clipboard()
    {
        const QString text = "Olá\n😀 \"quoted\"";
        QClipboard *clipboard = QGuiApplication::clipboard();

        m_app.invokeAndWait(s_platform, "Clipboard.setData", QJsonObject { { "text", text } });
        QCOMPARE(clipboard->text(), text);

        clipboard->setText(text + "2");
        QCOMPARE(m_app.invokeAndWait(s_platform, "Clipboard.getData", "text/plain"), QJsonObject({ { "text", text + "2" } }));
        QCOMPARE(m_app.invokeAndWait(s_platform, "Clipboard.hasStrings", "text/plain"), QJsonObject({ { "value", true } }));

        QCOMPARE(m_app.invokeAndWait(s_platform, "Clipboard.getData", "image/png"),
                 QJsonObject({ { "error", "Unknown Clipboard Format" } }));

        auto image = new QMimeData;
        image->setData("image/png", "x");
        clipboard->setMimeData(image);
        QCOMPARE(m_app.invokeAndWait(s_platform, "Clipboard.getData", "text/plain"), QJsonValue());
        QCOMPARE(m_app.invokeAndWait(s_platform, "Clipboard.hasStrings", "text/plain"), QJsonObject({ { "value", false } }));
    }

    // DESK-001
    void copyAndPaste()
    {
        using Field = ButtonApp::Field;
        QGuiApplication::clipboard()->setText("pasted");

        QVERIFY(ButtonApp::focusField(window(), Field::Single));
        ctrl({ Qt::Key_V, 55, 0x76, "\x16" });
        QTRY_COMPARE(m_app.text(Field::Single).text, "pasted");

        ctrl({ Qt::Key_A, 38, 0x61, "\x01" });
        QTRY_COMPARE(m_app.text(Field::Single).selectionExtent, 6);
        ctrl({ Qt::Key_X, 53, 0x78, "\x18" });
        QTRY_COMPARE(m_app.text(Field::Single).text, "");

        QGuiApplication::clipboard()->setText("other");
        ctrl({ Qt::Key_V, 55, 0x76, "\x16" });
        QTRY_COMPARE(m_app.text(Field::Single).text, "other");
        ctrl({ Qt::Key_A, 38, 0x61, "\x01" });
        QGuiApplication::clipboard()->clear();
        ctrl({ Qt::Key_C, 54, 0x63, "\x03" });
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), "other");
    }

    // DESK-007
    void systemSound()
    {
        XBell bell;
        QVERIFY(bell.isValid());

        m_app.invokeAndWait(s_platform, "SystemSound.play", "SystemSoundType.alert");
        QTRY_COMPARE(bell.count(), 1);

        m_app.invokeAndWait(s_platform, "SystemSound.play", "SystemSoundType.click");
        m_app.invokeAndWait(s_platform, "SystemSound.play", "SystemSoundType.tick");
        QTest::qWait(100);
        QCOMPARE(bell.count(), 1);
    }

    void exitApplication_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<bool>("allow");
        QTest::addColumn<int>("requests");
        QTest::addColumn<QString>("response");
        QTest::addColumn<int>("exitCode");

        QTest::newRow("allowed") << "cancelable" << true << 1 << "exit" << 7;
        QTest::newRow("vetoed") << "cancelable" << false << 1 << "cancel" << s_stillRunning;
        QTest::newRow("required") << "required" << false << 0 << "exit" << 7;
    }

    // DESK-001
    void exitApplication()
    {
        QFETCH(QString, type);
        QFETCH(bool, allow);
        QFETCH(int, requests);
        QFETCH(QString, response);
        QFETCH(int, exitCode);

        const int oldRequests = m_app.exitRequests();
        m_app.setAllowExit(allow);

        auto result = std::make_shared<QJsonValue>();
        m_app.invoke(s_platform, "System.exitApplication", QJsonObject { { "type", type }, { "exitCode", 7 } },
                     [result](const QJsonValue &value) { *result = value; });

        QCOMPARE(execApp(), exitCode);
        QTRY_COMPARE(*result, QJsonObject({ { "response", response } }));
        QCOMPARE(m_app.exitRequests() - oldRequests, requests);
        QVERIFY(window().isVisible());
    }

    // DESK-001
    void navigatorPop()
    {
        m_app.invoke(s_platform, "SystemNavigator.pop", {});
        QCOMPARE(execApp(), 0);
    }

    void quit_data()
    {
        QTest::addColumn<bool>("allow");
        QTest::addColumn<int>("exitCode");

        QTest::newRow("allowed") << true << 0;
        QTest::newRow("vetoed") << false << s_stillRunning;
    }

    // DESK-001
    void quit()
    {
        QFETCH(bool, allow);
        QFETCH(int, exitCode);

        const int oldRequests = m_app.exitRequests();
        m_app.setAllowExit(allow);
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);

        QEXPECT_FAIL("vetoed", "The app is not asked", Abort);
        QCOMPARE(execApp(), exitCode);
        QEXPECT_FAIL("allowed", "The app is not asked", Abort);
        QCOMPARE(m_app.exitRequests(), oldRequests + 1);
        QVERIFY(window().isVisible());
    }

    // DESK-001
    // WIN-005
    void closeWindow()
    {
        const int oldRequests = m_app.exitRequests();
        m_app.setAllowExit(false);

        // The second is ignored, the app is already being asked
        window().close();
        window().close();
        QTRY_COMPARE(m_app.exitRequests(), oldRequests + 1);
        QTest::qWait(200);
        QCOMPARE(m_app.exitRequests(), oldRequests + 1);
        QVERIFY(window().isVisible());
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);

        m_app.setAllowExit(true);
        QTimer::singleShot(0, &window(), &QWindow::close);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app.exitRequests(), oldRequests + 2);
        QVERIFY(!m_app.embedder().engine());
        QVERIFY(!window().isVisible());
    }

private:
    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    void setTitle(const QString &title)
    {
        m_app.invokeAndWait(s_platform, "SystemChrome.setApplicationSwitcherDescription",
                            QJsonObject { { "label", title }, { "primaryColor", 0 } });
    }

    void ctrl(const ButtonApp::NativeKey &key)
    {
        const ButtonApp::NativeKey control { Qt::Key_Control, 37, 0xffe3, {} };
        ButtonApp::sendKey(window(), QEvent::KeyPress, control);
        ButtonApp::sendKey(window(), QEvent::KeyPress, key, Qt::ControlModifier);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, key, Qt::ControlModifier);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, control, Qt::ControlModifier);
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestPlatform>(argc, argv);
}

#include "tst_platform.moc"
