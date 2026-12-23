/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <qpa/qwindowsysteminterface.h>

using namespace KDAB;

namespace {
struct NativeKey
{
    int qtKey;
    quint32 scanCode;
    quint32 keysym;
    QString text;
};

const NativeKey s_a = { Qt::Key_A, 0x26, 0x61, "a" };
const NativeKey s_enter = { Qt::Key_Return, 0x24, 0xff0d, "\r" };
const NativeKey s_shift = { Qt::Key_Shift, 0x32, 0xffe1, {} };
const NativeKey s_exclam = { Qt::Key_Exclam, 0x0a, 0x21, "!" };
const NativeKey s_1 = { Qt::Key_1, 0x0a, 0x31, "1" };
}

Q_DECLARE_METATYPE(NativeKey)

class TestKeyboard : public QObject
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
        m_app.resetKeys();
    }

    void pressAndRelease_data()
    {
        QTest::addColumn<NativeKey>("key");
        QTest::addColumn<qint64>("physical");
        QTest::addColumn<qint64>("logical");

        QTest::newRow("a") << s_a << qint64(0x70004) << qint64(0x61);
        QTest::newRow("enter") << s_enter << qint64(0x70028) << qint64(0x10000000d);
        QTest::newRow("shift") << s_shift << qint64(0x700e1) << qint64(0x200000102);
    }

    // INPUT-007
    void pressAndRelease()
    {
        QFETCH(NativeKey, key);
        QFETCH(qint64, physical);
        QFETCH(qint64, logical);

        const auto before = engineTime();
        send(QEvent::KeyPress, key);
        send(QEvent::KeyRelease, key);

        QEXPECT_FAIL("", "The framework never gets the key events", Abort);
        QTRY_COMPARE_WITH_TIMEOUT(m_app.keys().size(), 2, 200);
        const auto after = engineTime();

        const ButtonApp::Key press = m_app.keys().at(0);
        QCOMPARE(press.type, "down");
        QCOMPARE(press.physical, physical);
        QCOMPARE(press.logical, logical);
        QCOMPARE(press.character, key.text);
        QVERIFY(press.timestamp >= before && press.timestamp <= after);

        const ButtonApp::Key release = m_app.keys().at(1);
        QCOMPARE(release.type, "up");
        QCOMPARE(release.physical, physical);
        QCOMPARE(release.logical, logical);
        QVERIFY(release.timestamp >= press.timestamp && release.timestamp <= after);
    }

    // INPUT-007
    void autoRepeat()
    {
        send(QEvent::KeyPress, s_a);
        send(QEvent::KeyRelease, s_a, true);
        send(QEvent::KeyPress, s_a, true);
        send(QEvent::KeyRelease, s_a);

        QEXPECT_FAIL("", "The framework never gets the key events", Abort);
        QTRY_COMPARE_WITH_TIMEOUT(types(), QStringList({ "down", "repeat", "up" }), 200);
    }

    // INPUT-007
    void shiftReleasedBeforeKey()
    {
        send(QEvent::KeyPress, s_exclam);
        send(QEvent::KeyRelease, s_1);

        QEXPECT_FAIL("", "The framework never gets the key events", Abort);
        QTRY_COMPARE_WITH_TIMEOUT(types(), QStringList({ "down", "up" }), 200);
        QCOMPARE(m_app.keys().at(1).logical, m_app.keys().at(0).logical);
    }

    // INPUT-007
    void focusLossReleasesKeys()
    {
        send(QEvent::KeyPress, s_a);
        QCoreApplication::processEvents();
        QFocusEvent focusOut(QEvent::FocusOut);
        QCoreApplication::sendEvent(&window(), &focusOut);
        send(QEvent::KeyRelease, s_a);
        send(QEvent::KeyPress, s_enter);
        send(QEvent::KeyRelease, s_enter);

        QEXPECT_FAIL("", "The framework never gets the key events", Abort);
        QTRY_COMPARE_WITH_TIMEOUT(types(), QStringList({ "down", "up", "down", "up" }), 200);
        QCOMPARE(m_app.keys().at(1).physical, m_app.keys().at(0).physical);
    }

    void cleanupTestCase()
    {
        if (m_app.embedder().engine())
            window().close();
    }

private:
    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    // QTest::keyClick() doesn't set the native codes
    void send(QEvent::Type type, const NativeKey &key, bool autoRepeat = false)
    {
        QWindowSystemInterface::handleExtendedKeyEvent(&window(), type, key.qtKey, Qt::NoModifier, key.scanCode,
                                                       key.keysym, 0, key.text, autoRepeat);
    }

    QStringList types() const
    {
        QStringList result;
        for (const auto &key : m_app.keys())
            result << key.type;
        return result;
    }

    static std::chrono::microseconds engineTime()
    {
        return std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::nanoseconds(FlutterEngineGetCurrentTime()));
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestKeyboard>(argc, argv);
}

#include "tst_keyboard.moc"
