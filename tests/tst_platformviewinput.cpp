/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/
#include "PlatformViewApp.h"
#include "FlutterItem.h"

#include <QInputMethodEvent>
#include <QQuickWindow>

using namespace KDAB;
using Feature = Embedder::Feature;
using Field = ButtonApp::Field;
using NativeKey = ButtonApp::NativeKey;

static const NativeKey s_a = { Qt::Key_A, 38, 0x61, "a" };
static const NativeKey s_b = { Qt::Key_B, 56, 0x62, "b" };
static const NativeKey s_tab = { Qt::Key_Tab, 23, 0xff09, "\t" };
static const NativeKey s_backtab = { Qt::Key_Backtab, 23, 0xfe20, "" };
static const NativeKey s_left = { Qt::Key_Left, 113, 0xff51, "" };
static const NativeKey s_f5 = { Qt::Key_F5, 71, 0xffc2, "" };

/// Hover, wheel, keyboard and focus. The tests share one engine.
class TestPlatformViewInput : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Feature::MultiWindow));
        window().requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&window()));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    void init()
    {
        QTest::mouseMove(&window(), s_outside);
        QVERIFY(m_app.show({ 200, 200 }, {}, PlatformViewApp::s_inputType));
        m_app.resetKeys();
        m_app.resetScrollOffset();
    }

    void cleanup()
    {
        m_app.hidePlatformView();
        QTRY_VERIFY(!m_app.item());
    }

    // API-004
    void hover()
    {
        QVERIFY(!hovered());
        QTest::mouseMove(&window(), { 20, 70 });
        QTRY_VERIFY(hovered());
        QCOMPARE(hoverPos(), QPointF(20, 70));
        QTest::mouseMove(&window(), { 30, 80 });
        QTRY_COMPARE(hoverPos(), QPointF(30, 80));

        // To another widget, and out of the window
        QTest::mouseMove(&window(), s_outside);
        QTRY_VERIFY(!hovered());
        QTest::mouseMove(&window(), { 20, 70 });
        QTRY_VERIFY(hovered());
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(&window(), &leave);
        QTRY_VERIFY(!hovered());
    }

    // API-004
    void hoverAfterDraggingOut()
    {
        QTest::mouseMove(&window(), { 20, 70 });
        QTRY_VERIFY(hovered());
        QTest::mousePress(&window(), Qt::LeftButton, {}, { 20, 70 });
        QTest::mouseMove(&window(), s_outside);
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, s_outside);
        QTRY_VERIFY(!hovered());
    }

    // API-004
    void hoverWhileScrolling()
    {
        QTest::mouseMove(&window(), { 20, 40 });
        QTRY_COMPARE(hoverPos(), QPointF(20, 40));

        // The mouse doesn't move, but the view does
        wheel({ 20, 40 }, -120);
        QTRY_COMPARE(m_app.scrollOffset(), 53);
        QTRY_COMPARE(hoverPos(), QPointF(20, 93));
    }

    // API-004
    void cursor()
    {
        QTest::mouseMove(&window(), { 150, 50 });
        QTRY_COMPARE(window().cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseMove(&window(), { 20, 70 });
        QTRY_COMPARE(window().cursor().shape(), Qt::ArrowCursor);
        QTest::mouseMove(&window(), { 150, 50 });
        QTRY_COMPARE(window().cursor().shape(), Qt::PointingHandCursor);

        // Flutter's own
        QTest::mouseMove(&window(), ButtonApp::fieldCenter(window(), Field::Single));
        QTRY_COMPARE(window().cursor().shape(), Qt::IBeamCursor);
        QTest::mouseMove(&window(), { 150, 50 });
        QTRY_COMPARE(window().cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseMove(&window(), s_outside);
        QTRY_COMPARE(window().cursor().shape(), Qt::ArrowCursor);
    }

    // API-004
    void covered()
    {
        QTest::mouseMove(&window(), { 150, 50 });
        QTRY_VERIFY(hovered());
        QTRY_COMPARE(window().cursor().shape(), Qt::PointingHandCursor);

        // The mouse doesn't move
        showWith({ { "covered", true } });
        QTRY_VERIFY(!hovered());
        QTRY_COMPARE(window().cursor().shape(), Qt::ArrowCursor);

        QTest::mouseMove(&window(), { 20, 150 });
        wheel({ 20, 150 }, -120);
        waitForFlutter();
        QVERIFY(!hovered());
        QCOMPARE(contentY(), 0);

        showWith({});
        waitForFlutter();
        QTest::mouseMove(&window(), { 20, 151 });
        QTRY_COMPARE(hoverPos(), QPointF(20, 151));
    }

    // API-004
    void rotated()
    {
        showWith({ { "quarterTurns", 1 } });
        waitForFlutter();
        QTest::mouseMove(&window(), { 150, 20 });
        QTRY_COMPARE(hoverPos(), QPointF(20, 50));
    }

    // API-004
    void wheelInsideView()
    {
        QTest::mouseMove(&window(), { 20, 150 });
        wheel({ 20, 150 }, -120);
        QTRY_VERIFY(contentY() > 0);

        // Until the end, then it's Flutter's turn
        for (int i = 0; i < 20 && !atEnd(); ++i) {
            QTRY_VERIFY(!itemOf("flickable")->property("moving").toBool());
            if (!atEnd())
                wheel({ 20, 150 }, -120);
            waitForFlutter();
        }
        QVERIFY(atEnd());
        QCOMPARE(m_app.scrollOffset(), 0);
        wheel({ 20, 150 }, -120);
        QTRY_VERIFY(m_app.scrollOffset() > 0);
    }

    // API-004
    void wheelNotUsedByView()
    {
        m_app.item()->setProperty("acceptWheel", false);
        wheel({ 20, 150 }, -120);
        QTRY_COMPARE(m_app.scrollOffset(), 53);
        QCOMPARE(contentY(), 0);

        // Outside the view
        m_app.resetScrollOffset();
        wheel(ButtonApp::listCenter(window()), -120);
        QTRY_VERIFY(m_app.scrollOffset() > 0);
    }

    void trackpad_data()
    {
        QTest::addColumn<bool>("viewAccepts");

        QTest::newRow("view") << true;
        QTest::newRow("flutter") << false;
    }

    // API-004
    void trackpad()
    {
        QFETCH(bool, viewAccepts);

        m_app.item()->setProperty("acceptWheel", viewAccepts);
        m_app.resetPointers();
        wheel({ 20, 150 }, 0, Qt::ScrollBegin);
        for (int i = 0; i < 3; ++i) {
            wheel({ 20, 150 }, -20, Qt::ScrollUpdate);
            QTest::qWait(20);
        }
        wheel({ 20, 150 }, 0, Qt::ScrollEnd);

        if (viewAccepts) {
            QTRY_VERIFY(contentY() > 0);
            waitForFlutter();
            QCOMPARE(m_app.scrollOffset(), 0);
            QCOMPARE(m_app.pointers({ "panZoomStart" }).size(), 0);
        } else {
            QTRY_COMPARE(m_app.pointers({ "panZoomEnd" }).size(), 1);
            QCOMPARE(m_app.pointers({ "panZoomStart" }).size(), 1);
            QCOMPARE(m_app.pointers({ "panZoomUpdate" }).size(), 3);
            QCOMPARE(contentY(), 0);
        }
    }

    // API-004
    void pluginRegisteredAgain()
    {
        // With hit tests on their way
        for (int i = 0; i < 5; ++i)
            QTest::mouseMove(&window(), { 20 + i, 70 });
        m_app.invokeAndWait("registerPlugins", {});
        QTest::mouseMove(&window(), { 30, 80 });
        QTRY_COMPARE(hoverPos(), QPointF(30, 80));
    }

    // API-004
    void typing()
    {
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        type(s_a);
        type(s_b);
        type(s_left);
        type(s_a);
        QTRY_COMPARE(text("first"), "aab");
        QVERIFY(m_app.log("keyLog").contains("release 65;"));

        // Flutter only knows about the ones the view doesn't use
        QCOMPARE(m_app.keys().size(), 0);
        type(s_f5);
        QTRY_COMPARE(m_app.keys().size(), 2);
        QCOMPARE(m_app.keys().at(0).type, "down");
        QCOMPARE(m_app.keys().at(1).type, "up");
    }

    // API-004
    void inertClickKeepsFocus()
    {
        QVERIFY(ButtonApp::focusField(window(), Field::Password));
        QTest::mouseClick(&window(), Qt::LeftButton, {}, { 20, 70 });
        waitForFlutter();
        type(s_a);
        waitForFlutter();
        QCOMPARE(text("first"), "");
        QVERIFY(!itemOf("first")->hasActiveFocus());
    }

    // API-004
    void movingFocusToFlutter()
    {
        const QString before = m_app.text(Field::Single).text;
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        type(s_a);
        QTRY_COMPARE(text("first"), "a");

        ButtonApp::click(window(), ButtonApp::fieldCenter(window(), Field::Single));
        QTRY_VERIFY(!itemOf("first")->hasActiveFocus());
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
        type(s_b);
        QTRY_COMPARE(m_app.text(Field::Single).text.size(), before.size() + 1);
        QCOMPARE(text("first"), "a");

        // And back, not as a double click
        clickItem("second");
        QTRY_VERIFY(itemOf("second")->hasActiveFocus());
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        type(s_b);
        QTRY_COMPARE(text("first").size(), 2);
        QCOMPARE(m_app.text(Field::Single).text.size(), before.size() + 1);
    }

    // API-004
    void heldKeyWhileFocusMoves()
    {
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        send(QEvent::KeyPress, s_a);
        QTRY_COMPARE(text("first"), "a");
        ButtonApp::click(window(), ButtonApp::fieldCenter(window(), Field::Single));
        QTRY_VERIFY(!itemOf("first")->hasActiveFocus());
        send(QEvent::KeyRelease, s_a);
        type(s_f5);

        // An unexpected release would be an assertion in the framework
        QTRY_COMPARE(m_app.keys().size(), 2);
        QCOMPARE(m_app.keys().at(0).character, "");
    }

    // API-004
    void tab()
    {
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        type(s_tab);
        QTRY_VERIFY(itemOf("second")->hasActiveFocus());
        type(s_backtab, Qt::ShiftModifier);
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        type(s_tab);
        QTRY_VERIFY(itemOf("second")->hasActiveFocus());
        QCOMPARE(m_app.keys().size(), 0);

        // The last one, so it leaves the view
        type(s_tab);
        QTRY_VERIFY(!itemOf("first")->hasActiveFocus() && !itemOf("second")->hasActiveFocus());
        type(s_a);
        QTRY_COMPARE(m_app.keys().size(), 4);
        QCOMPARE(text("first") + text("second"), "");
    }

    // API-004
    void tabIntoView()
    {
        clickItem("second");
        QTRY_VERIFY(itemOf("second")->hasActiveFocus());
        type(s_tab);
        QTRY_VERIFY(!itemOf("first")->hasActiveFocus() && !itemOf("second")->hasActiveFocus());
        // There are other widgets in between
        for (int i = 0; i < 10 && !itemOf("first")->hasActiveFocus(); ++i) {
            type(s_tab);
            waitForFlutter();
        }
        QVERIFY(itemOf("first")->hasActiveFocus());
        type(s_a);
        QTRY_COMPARE(text("first"), "a");
    }

    // API-004
    void shortcut()
    {
        clickItem("second");
        QTRY_VERIFY(itemOf("second")->hasActiveFocus());
        QTest::keyClick(&window(), Qt::Key_J, Qt::ControlModifier);
        QTRY_COMPARE(m_app.item()->property("shortcuts").toInt(), 1);
        QCOMPARE(text("second"), "");
    }

    // API-004
    void inputMethod()
    {
        clickItem("second");
        QTRY_VERIFY(itemOf("second")->hasActiveFocus());
        QInputMethodEvent preedit("ni", {});
        QCoreApplication::sendEvent(&window(), &preedit);
        QCOMPARE(itemOf("second")->property("preeditText").toString(), "ni");
        QInputMethodEvent commit;
        commit.setCommitString("你");
        QCoreApplication::sendEvent(&window(), &commit);
        QCOMPARE(text("second"), "你");

        // The position is the one in the window
        QInputMethodQueryEvent query(Qt::ImEnabled | Qt::ImCursorRectangle | Qt::ImSurroundingText);
        QCoreApplication::sendEvent(&window(), &query);
        QCOMPARE(query.value(Qt::ImEnabled).toBool(), true);
        QCOMPARE(query.value(Qt::ImSurroundingText).toString(), "你");
        const QRectF caret = query.value(Qt::ImCursorRectangle).toRectF();
        QCOMPARE(caret.y(), itemOf("second")->property("cursorRectangle").toRectF().y() + 20);

        wheel({ 20, 70 }, -60);
        QTRY_VERIFY(m_app.scrollOffset() > 0);
        QTRY_COMPARE(caretY(), caret.y() - m_app.scrollOffset());
    }

    // API-004
    void windowLosesFocus()
    {
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        QWindow other;
        other.resize(100, 100);
        other.show();
        other.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        QTRY_VERIFY(!itemOf("first")->hasActiveFocus());

        window().requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&window()));
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        type(s_a);
        QTRY_COMPARE(text("first"), "a");
    }

    // API-004
    void disposedWithFocus()
    {
        clickItem("first");
        QTRY_VERIFY(itemOf("first")->hasActiveFocus());
        m_app.hidePlatformView();
        QTRY_VERIFY(!m_app.item());
        type(s_a);
        QTRY_COMPARE(m_app.keys().size(), 2);
    }

    // API-004
    void insideFlutterItem()
    {
        PlatformViewApp app;
        QVERIFY(app.run(Feature::Offscreen));
        QQuickWindow quickWindow;
        quickWindow.resize(700, 700);
        FlutterItem flutterItem(quickWindow.contentItem());
        flutterItem.setY(50);
        flutterItem.setSize({ 700, 650 });
        flutterItem.setFlutterWindow(&app.window());
        quickWindow.show();
        quickWindow.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&quickWindow));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        QVERIFY(app.show({ 200, 200 }, {}, PlatformViewApp::s_inputType));

        QTest::mouseMove(&quickWindow, { 150, 100 });
        QTRY_COMPARE(app.item()->property("hoverPos").toPointF(), QPointF(150, 50));
        QTRY_COMPARE(flutterItem.cursor().shape(), Qt::PointingHandCursor);

        QTest::mouseClick(&quickWindow, Qt::LeftButton, {}, { 20, 60 });
        const auto first = app.item()->property("first").value<QQuickItem *>();
        QTRY_VERIFY(first->hasActiveFocus());
        ButtonApp::sendKey(quickWindow, QEvent::KeyPress, s_a);
        ButtonApp::sendKey(quickWindow, QEvent::KeyRelease, s_a);
        QTRY_COMPARE(first->property("text").toString(), "a");
    }

private:
    /// On the background, away from the view and the other widgets
    static constexpr QPoint s_outside = { 20, 320 };

    FlutterWindow &window() const
    {
        return m_app.window();
    }

    QQuickItem *itemOf(const char *name) const
    {
        return m_app.item()->property(name).value<QQuickItem *>();
    }

    QString text(const char *name) const
    {
        return itemOf(name)->property("text").toString();
    }

    bool hovered() const
    {
        return m_app.item()->property("hovered").toBool();
    }

    QPointF hoverPos() const
    {
        return m_app.item()->property("hoverPos").toPointF();
    }

    qreal contentY() const
    {
        return itemOf("flickable")->property("contentY").toReal();
    }

    bool atEnd() const
    {
        return itemOf("flickable")->property("atYEnd").toBool();
    }

    qreal caretY() const
    {
        QInputMethodQueryEvent query(Qt::ImCursorRectangle);
        QCoreApplication::sendEvent(&window(), &query);
        return query.value(Qt::ImCursorRectangle).toRectF().y();
    }

    void clickItem(const char *name)
    {
        QTest::mouseClick(&window(), Qt::LeftButton, {}, itemOf(name)->mapToScene({ 5, 10 }).toPoint());
    }

    void send(QEvent::Type type, const NativeKey &key, Qt::KeyboardModifiers modifiers = {})
    {
        ButtonApp::sendKey(window(), type, key, modifiers);
    }

    void type(const NativeKey &key, Qt::KeyboardModifiers modifiers = {})
    {
        send(QEvent::KeyPress, key, modifiers);
        send(QEvent::KeyRelease, key, modifiers);
    }

    void wheel(QPointF pos, int delta, Qt::ScrollPhase phase = Qt::NoScrollPhase)
    {
        const QPoint pixels = phase == Qt::NoScrollPhase ? QPoint() : QPoint(0, delta);
        QWheelEvent ev(pos, window().mapToGlobal(pos), pixels, { 0, delta }, {}, {}, phase, false);
        ev.setTimestamp(m_timestamp += 20);
        QCoreApplication::sendEvent(&window(), &ev);
    }

    /// Changes how the current view is shown
    void showWith(const QJsonObject &options)
    {
        m_app.showPlatformView(PlatformViewApp::s_inputType, { 200, 200 }, {}, options);
    }

    /// For checking that nothing happens. The app handled what was sent before, and the frame that came out of it.
    void waitForFlutter()
    {
        m_app.invokeAndWait("flutter/platform_views", "clearFocus", -2);
        QTest::qWait(100);
    }

    PlatformViewApp m_app;
    ulong m_timestamp = 1000;
};

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    return runFlutterTest<TestPlatformViewInput>(argc, argv);
}

#include "tst_platformviewinput.moc"
