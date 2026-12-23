/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QScreen>
#include <QtGui/private/qhighdpiscaling_p.h>

using namespace KDAB;

class TestButtonClick : public QObject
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

    // WIN-001
    // INPUT-001
    // API-001
    // INFRA-001
    void clickButton()
    {
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);

        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 2);
    }

    // INPUT-001
    void clickOutsideButton()
    {
        ButtonApp::click(window(), QPoint(10, 10));

        // Events are ordered, so once this one arrives the previous one was already handled
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_VERIFY(m_app.clicks(0) > 0);
        QCOMPARE(m_app.clicks(0), 1);
    }

    void otherButtons_data()
    {
        QTest::addColumn<Qt::MouseButton>("button");
        QTest::addColumn<int>("expected");

        QTest::newRow("right") << Qt::RightButton << int(kFlutterPointerButtonMouseSecondary);
        QTest::newRow("middle") << Qt::MiddleButton << int(kFlutterPointerButtonMouseMiddle);
        QTest::newRow("back") << Qt::BackButton << int(kFlutterPointerButtonMouseBack);
        QTest::newRow("forward") << Qt::ForwardButton << int(kFlutterPointerButtonMouseForward);
    }

    // INPUT-003
    void otherButtons()
    {
        QFETCH(Qt::MouseButton, button);
        QFETCH(int, expected);

        QTest::mouseClick(&window(), button, {}, ButtonApp::center(window()));

        QTRY_COMPARE(m_app.buttons().size(), 2);
        QCOMPARE(m_app.buttons(), QList<int>({ expected, 0 }));
        QTest::qWait(50);
        QCOMPARE(m_app.clicks(0), 0);
    }

    // INPUT-003
    void twoButtonsAtOnce()
    {
        const QPoint pos = ButtonApp::center(window());
        QTest::mousePress(&window(), Qt::LeftButton, {}, pos);
        QTest::mousePress(&window(), Qt::RightButton, {}, pos);
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, pos);
        QTest::mouseRelease(&window(), Qt::RightButton, {}, pos);

        QTRY_COMPARE(m_app.buttons(), QList<int>({ 1, 3, 2, 0 }));
    }

    // INPUT-009
    void doubleClickButton()
    {
        QTest::mouseDClick(&window(), Qt::LeftButton, {}, ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 2);
    }

    // INPUT-010
    void pointerTimestamp()
    {
        const auto engineTime = [] {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::nanoseconds(FlutterEngineGetCurrentTime()));
        };

        const auto before = engineTime();
        ButtonApp::click(window(), ButtonApp::center(window()));
        const auto after = engineTime();

        QTRY_VERIFY(m_app.lastPointerDown());
        const auto timestamp = *m_app.lastPointerDown();
        QVERIFY(timestamp >= before && timestamp <= after);
    }

    // WIN-002
    void clickAfterResize()
    {
        const QPoint oldCenter = ButtonApp::center(window());
        window().resize(600, 400);
        QTRY_COMPARE(window().size(), QSize(600, 400));
        QVERIFY(ButtonApp::center(window()) != oldCenter);

        QTRY_VERIFY_WITH_TIMEOUT((ButtonApp::click(window(), ButtonApp::center(window())),
                                  QTest::qWait(50), m_app.clicks(0) > 0),
                                 5000);
    }

    // WIN-006
    // WIN-007
    void devicePixelRatioChange()
    {
        const qreal oldRatio = window().devicePixelRatio();
        const auto restore = qScopeGuard([this] { setScreenFactor(1); });
        setScreenFactor(2);
        QCOMPARE(window().devicePixelRatio(), oldRatio * 2);
        m_app.resetClicks();

        // Would miss the button if Flutter still used the old ratio
        QTRY_VERIFY_WITH_TIMEOUT((ButtonApp::click(window(), ButtonApp::center(window()) - QPoint(80, 0)),
                                  QTest::qWait(50), m_app.clicks(0) > 0),
                                 5000);
    }

    void cleanupTestCase()
    {
        if (m_app.embedder().engine())
            window().close();
    }

private:
    /// Like when the user changes the scale in the desktop settings
    void setScreenFactor(qreal factor)
    {
        QScreen *screen = window().screen();
        QHighDpiScaling::setScreenFactor(screen, factor);
        const qreal dpi = screen->logicalDotsPerInch();
        QWindowSystemInterface::handleScreenLogicalDotsPerInchChange(screen, dpi, dpi);
        QCoreApplication::processEvents();
    }

    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestButtonClick>(argc, argv);
}

#include "tst_buttonclick.moc"
