/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QJsonObject>
#include <QNativeGestureEvent>
#include <QPointingDevice>

using namespace KDAB;
using Field = ButtonApp::Field;

class TestPointer : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Embedder::Feature::MultiWindow));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    void init()
    {
        QTest::mouseMove(&window(), QPoint(5, 200));
        leave(window());
        // A round trip, so the events of the previous test are gone
        m_app.resetClicks();
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);
        leave(window());
        QTRY_VERIFY(!m_app.pointers({ "exit" }).isEmpty());
        QTest::qWait(50);
        m_app.resetPointers();
        m_app.resetClicks();
    }

    // INPUT-002
    void hover()
    {
        enter(window(), QPoint(20, 200));
        QTest::mouseMove(&window(), QPoint(30, 210));
        QTest::mouseMove(&window(), QPoint(40, 220));

        QTRY_VERIFY(!hovers().isEmpty() && hovers().last() == QPointF(40, 220));
        QVERIFY(m_app.pointers({ "move" }).isEmpty());
        QVERIFY(m_app.buttons().isEmpty());
    }

    // INPUT-002
    void drag()
    {
        QTest::mousePress(&window(), Qt::LeftButton, {}, QPoint(20, 200));
        QTest::mouseMove(&window(), QPoint(30, 210));
        QTest::mouseMove(&window(), QPoint(40, 220));
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, QPoint(40, 220));

        QTRY_COMPARE(m_app.buttons(), QList<int>({ 1, 1, 1, 0 }));
        QCOMPARE(m_app.pointers({ "move" }).at(0).pos, QPointF(30, 210));
        QCOMPARE(m_app.pointers({ "move" }).at(1).pos, QPointF(40, 220));
    }

    // INPUT-002
    void dragSelectsText()
    {
        const QPoint center = ButtonApp::fieldCenter(window(), Field::Single);
        QVERIFY(ButtonApp::focusField(window(), Field::Single));

        QInputMethodEvent ev;
        ev.setCommitString("some long text to select");
        QCoreApplication::sendEvent(&window(), &ev);
        QTRY_COMPARE(m_app.text(Field::Single).selectionBase, 24);

        const int left = center.x() - 150;
        QTest::mousePress(&window(), Qt::LeftButton, {}, QPoint(left + 20, 12));
        QTest::mouseMove(&window(), QPoint(left + 50, 12));
        QTest::mouseMove(&window(), QPoint(left + 90, 12));
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, QPoint(left + 90, 12));

        QTRY_VERIFY(m_app.text(Field::Single).selectionExtent > m_app.text(Field::Single).selectionBase);
    }

    // DESK-002
    void cursor()
    {
        const auto shape = [this] { return window().cursor().shape(); };

        enter(window(), ButtonApp::fieldCenter(window(), Field::Single));
        QTRY_COMPARE(shape(), Qt::IBeamCursor);

        QTest::mouseMove(&window(), QPoint(20, 200));
        QTRY_COMPARE(shape(), Qt::ArrowCursor);
    }

    void cursorShapes_data()
    {
        QTest::addColumn<Qt::CursorShape>("shape");

        QTest::newRow("click") << Qt::PointingHandCursor;
        QTest::newRow("none") << Qt::BlankCursor;
        QTest::newRow("resizeLeftRight") << Qt::SizeHorCursor;
        QTest::newRow("resizeUpDown") << Qt::SizeVerCursor;
        // These two are easy to swap
        QTest::newRow("resizeUpLeftDownRight") << Qt::SizeFDiagCursor;
        QTest::newRow("resizeUpRightDownLeft") << Qt::SizeBDiagCursor;
        QTest::newRow("zoomIn") << Qt::ArrowCursor;
        QTest::newRow("unknown") << Qt::ArrowCursor;
    }

    // DESK-002
    void cursorShapes()
    {
        QFETCH(Qt::CursorShape, shape);

        window().setCursor(Qt::WaitCursor);
        const QJsonObject args = { { "device", 0 }, { "kind", QTest::currentDataTag() } };
        QVERIFY(m_app.invokeAndWait("flutter/mousecursor", "activateSystemCursor", args).isNull());
        QCOMPARE(window().cursor().shape(), shape);
    }

    // INPUT-005
    void enterAndLeave()
    {
        enter(window(), QPoint(20, 200));
        QTRY_COMPARE(m_app.pointers({ "enter" }).size(), 1);
        QCOMPARE(m_app.pointers({ "enter" }).at(0).pos, QPointF(20, 200));
        QVERIFY(m_app.pointers({ "exit" }).isEmpty());

        leave(window());
        QTRY_COMPARE(m_app.pointers({ "exit" }).size(), 1);

        // Would abort the engine if sent twice
        leave(window());
        enter(window(), QPoint(20, 200));
        QTRY_COMPARE(m_app.pointers({ "enter" }).size(), 2);
    }

    // INPUT-005
    void leaveWhileDragging()
    {
        QTest::mousePress(&window(), Qt::LeftButton, {}, QPoint(20, 200));
        leave(window());
        QTest::mouseMove(&window(), QPoint(-10, 200));
        QTRY_COMPARE(m_app.buttons(), QList<int>({ 1, 1 }));
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, QPoint(-10, 200));

        QTRY_COMPARE(m_app.buttons(), QList<int>({ 1, 1, 0 }));
        QTRY_VERIFY(!m_app.pointers({ "exit" }).isEmpty());

        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);
    }

    // INPUT-004
    void wheel()
    {
        const QPoint pos = ButtonApp::listCenter(window());
        const double offset = m_app.scrollOffset();

        // Towards the user
        wheelEvent(pos, {}, { 0, -120 });
        QTRY_COMPARE(m_app.scrollOffset(), offset + 53);
        wheelEvent(pos, {}, { 0, 120 });
        QTRY_COMPARE(m_app.scrollOffset(), offset);

        wheelEvent(pos, {}, { -240, 0 });
        QTRY_COMPARE(m_app.pointers({ "scroll" }).size(), 3);
        QCOMPARE(m_app.pointers({ "scroll" }).at(2).values, QList<double>({ 106, 0 }));
        QCOMPARE(m_app.pointers({ "scroll" }).at(2).pos, QPointF(pos));
    }

    // INPUT-004
    void wheelWhileDragging()
    {
        const QPoint pos = ButtonApp::listCenter(window());
        QTest::mousePress(&window(), Qt::LeftButton, {}, pos);
        wheelEvent(pos + QPoint(5, 5), {}, { 0, -120 });
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, pos + QPoint(5, 5));
        QTRY_COMPARE(m_app.pointers({ "scroll" }).size(), 1);
        QTRY_COMPARE(m_app.buttons().last(), 0);
    }

    // INPUT-004
    void trackpadScroll()
    {
        const QPoint pos = ButtonApp::listCenter(window());
        const double offset = m_app.scrollOffset();

        wheelEvent(pos, {}, {}, Qt::ScrollBegin);
        for (int i = 0; i < 5; ++i)
            wheelEvent(pos, { 0, -20 }, { 0, -40 }, Qt::ScrollUpdate);
        wheelEvent(pos, { 0, -20 }, { 0, -40 }, Qt::ScrollMomentum);
        wheelEvent(pos, { 0, -20 }, { 0, -40 }, Qt::ScrollMomentum);
        wheelEvent(pos, {}, {}, Qt::ScrollEnd);

        QTRY_COMPARE(m_app.pointers({ "panZoomEnd" }).size(), 1);
        QCOMPARE(m_app.pointers({ "panZoomStart" }).size(), 1);
        const auto updates = m_app.pointers({ "panZoomUpdate" });
        QCOMPARE(updates.size(), 5);
        QCOMPARE(updates.last().values, QList<double>({ 0, -100, 1, 0 }));
        QVERIFY(m_app.pointers({ "scroll" }).isEmpty());
        QTRY_VERIFY(m_app.scrollOffset() > offset + 50);
    }

    // INPUT-004
    void trackpadPinchAndRotate()
    {
        const QPoint pos = ButtonApp::center(window());
        gesture(Qt::BeginNativeGesture, pos);
        gesture(Qt::ZoomNativeGesture, pos, 0.5);
        gesture(Qt::ZoomNativeGesture, pos, 1);
        gesture(Qt::RotateNativeGesture, pos, 90);
        gesture(Qt::PanNativeGesture, pos, 0, { 10, 20 });
        gesture(Qt::EndNativeGesture, pos);

        QTRY_COMPARE(m_app.pointers({ "panZoomEnd" }).size(), 1);
        const auto updates = m_app.pointers({ "panZoomUpdate" });
        QCOMPARE(updates.size(), 4);
        QCOMPARE(updates.last().values, QList<double>({ 10, 20, 3, M_PI / 2 }));
    }

    // INPUT-005
    void movingBetweenWindows()
    {
        FlutterWindow *secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        const FlutterViewId id = secondary->id();
        QTRY_VERIFY_WITH_TIMEOUT(secondary->isVisible() && m_app.isReady(id), 10000);
        m_app.resetPointers();

        // In both orders
        enter(window(), QPoint(20, 200));
        enter(*secondary, QPoint(30, 200));
        leave(window());
        QTRY_VERIFY(lastView("enter") == id);
        QCOMPARE(lastView("exit"), 0);
        leave(*secondary);
        enter(window(), QPoint(20, 200));
        QTRY_VERIFY(lastView("enter") == 0);
        QCOMPARE(lastView("exit"), id);

        // The release never arrives
        QTest::mousePress(secondary, Qt::LeftButton, {}, QPoint(20, 200));
        secondary->close();
        QTest::mouseRelease(&window(), Qt::LeftButton, {}, QPoint(20, 200));
        m_app.resetClicks();
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);
    }

    // INPUT-001
    // INPUT-007
    void clickAfterKeys()
    {
        clickWithKeys(window());
        QEXPECT_FAIL("", "The click overtakes the second key", Continue);
        QCOMPARE(m_app.keysBeforePointerDown(), 2);
    }

    // INPUT-001
    // INPUT-007
    void clickInOtherWindowAfterKeys()
    {
        FlutterWindow *secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        QTRY_VERIFY_WITH_TIMEOUT(secondary->isVisible() && m_app.isReady(secondary->id()), 10000);

        enter(window(), QPoint(20, 200));
        clickWithKeys(*secondary);
        QEXPECT_FAIL("", "The click overtakes the second key", Continue);
        QCOMPARE(m_app.keysBeforePointerDown(), 2);
        secondary->close();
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

    /// Doesn't wait between the events. The keys go to the main window.
    void clickWithKeys(FlutterWindow &target)
    {
        const ButtonApp::NativeKey shift = { Qt::Key_Shift, 0x32, 0xffe1, {} };
        const ButtonApp::NativeKey control = { Qt::Key_Control, 0x25, 0xffe3, {} };

        m_app.resetKeys();
        ButtonApp::sendKey(window(), QEvent::KeyPress, shift);
        ButtonApp::sendKey(window(), QEvent::KeyPress, control);
        if (&target != &window()) {
            leave(window());
            enter(target, ButtonApp::center(target));
        }
        ButtonApp::click(target, ButtonApp::center(target));
        ButtonApp::sendKey(window(), QEvent::KeyRelease, control);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, shift);
        QTRY_COMPARE(m_app.clicks(target.id()), 1);
        QTRY_COMPARE(m_app.keys().size(), 4);
    }

    static void enter(QWindow &window, QPoint pos)
    {
        QEnterEvent ev(pos, pos, window.mapToGlobal(pos));
        QCoreApplication::sendEvent(&window, &ev);
    }

    static void leave(QWindow &window)
    {
        QEvent ev(QEvent::Leave);
        QCoreApplication::sendEvent(&window, &ev);
    }

    void wheelEvent(QPoint pos, QPoint pixelDelta, QPoint angleDelta, Qt::ScrollPhase phase = Qt::NoScrollPhase)
    {
        QWheelEvent ev(pos, window().mapToGlobal(pos), pixelDelta, angleDelta, QGuiApplication::mouseButtons(), {}, phase, false);
        QCoreApplication::sendEvent(&window(), &ev);
    }

    void gesture(Qt::NativeGestureType type, QPointF pos, double value = 0, QPointF delta = {})
    {
        QNativeGestureEvent ev(type, QPointingDevice::primaryPointingDevice(), 2, pos, pos, window().mapToGlobal(pos), value, delta);
        QCoreApplication::sendEvent(&window(), &ev);
    }

    QList<QPointF> hovers() const
    {
        QList<QPointF> result;
        for (const auto &pointer : m_app.pointers({ "hover" }))
            result << pointer.pos;
        return result;
    }

    FlutterViewId lastView(const QString &type) const
    {
        const auto pointers = m_app.pointers({ type });
        return pointers.isEmpty() ? -1 : pointers.last().view;
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestPointer>(argc, argv);
}

#include "tst_pointer.moc"
