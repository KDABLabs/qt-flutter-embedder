/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/
#include "ButtonApp.h"
#include "FlutterItem.h"
#include "QmlPlatformView.h"

#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QtGui/private/qhighdpiscaling_p.h>

using namespace KDAB;
using Feature = Embedder::Feature;

static const QString s_type = "test-view";

/// The QML view sets itself here
class Probe : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item WRITE setItem)
public:
    QQuickItem *item() const { return m_item; }
    void setItem(QQuickItem *item) { m_item = item; }

private:
    QPointer<QQuickItem> m_item;
};

/// An app with the QML view registered
class PlatformViewApp : public ButtonApp
{
public:
    PlatformViewApp()
    {
        m_qmlEngine.rootContext()->setContextProperty("probe", &m_probe);
        beforeRun = [this](Embedder &embedder) {
            QmlPlatformView::registerType(embedder, s_type.toStdString(), QUrl::fromLocalFile(QML_DIR "/TestView.qml"), &m_qmlEngine);
            QmlPlatformView::registerType(embedder, "missing", QUrl::fromLocalFile(QML_DIR "/Missing.qml"));
            QmlPlatformView::registerType(embedder, "not-an-item", QUrl::fromLocalFile(QML_DIR "/NotAnItem.qml"));
        };
    }

    /// The root of the last created view, nullptr if it was destroyed
    QQuickItem *item() const
    {
        return m_probe.item();
    }

    bool show(QSize size, const QJsonObject &params = {})
    {
        const auto count = platformViews().size();
        showPlatformView(s_type, size, params);
        return QTest::qWaitFor([&] { return platformViews().size() > count; }) && item();
    }

    QString log(const char *name) const
    {
        return item()->property(name).toString();
    }

    FlutterWindow &window() const
    {
        return embedder().mainWindow();
    }

private:
    Probe m_probe;
    QQmlEngine m_qmlEngine;
};

/// The tests share one engine, except for the ones about rendering and lifetime
class TestPlatformView : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Feature::MultiWindow));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    void cleanup()
    {
        m_app.hidePlatformView();
        QTRY_VERIFY(!m_app.item());
    }

    void rendering_data()
    {
        QTest::addColumn<Embedder::Features>("features");

        QTest::newRow("gl") << Embedder::Features(Feature::GL);
        QTest::newRow("gles") << Embedder::Features(Feature::GLES);
        QTest::newRow("impeller-gl") << (Embedder::Features(Feature::GL) | Feature::Impeller);
        QTest::newRow("impeller-gles") << (Embedder::Features(Feature::GLES) | Feature::Impeller);
    }

    // API-004
    void rendering()
    {
        QFETCH(Embedder::Features, features);

        PlatformViewApp app;
        QVERIFY(app.run(features));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);

        QVERIFY(app.show({ 200, 100 }));
        QTRY_COMPARE(pixel(app.window(), { 100, 10 }), QColor("green"));
        QTRY_COMPARE(pixel(app.window(), { 190, 90 }), QColor("blue"));

        app.item()->setProperty("topColor", QColor(Qt::yellow));
        QTRY_COMPARE(pixel(app.window(), { 100, 10 }), QColor(Qt::yellow));

        // The state of Flutter's own rendering is intact
        QCOMPARE(pixel(app.window(), { 32, app.window().height() / 2 }), QColor(Qt::red));
    }

    // API-004
    void creationParams()
    {
        QVERIFY(m_app.show({ 200, 100 }, { { "topColor", "red" }, { "bottomColor", "cyan" } }));
        QTRY_COMPARE(pixel(m_app.window(), { 100, 10 }), QColor(Qt::red));
        QTRY_COMPARE(pixel(m_app.window(), { 100, 90 }), QColor(Qt::cyan));
    }

    // API-004
    void resize()
    {
        QVERIFY(m_app.show({ 200, 100 }));
        const QPointer item = m_app.item();
        QCOMPARE(item->size(), QSizeF(200, 100));

        m_app.showPlatformView(s_type, { 260, 200 });
        QTRY_COMPARE(item->size(), QSizeF(260, 200));
        QTRY_COMPARE(pixel(m_app.window(), { 250, 95 }), QColor("green"));
        QTRY_COMPARE(pixel(m_app.window(), { 250, 105 }), QColor("blue"));
        QTRY_COMPARE(pixel(m_app.window(), { 250, 190 }), QColor("blue"));
        QCOMPARE(m_app.item(), item);

        m_app.showPlatformView(s_type, { 80, 40 });
        QTRY_COMPARE(item->size(), QSizeF(80, 40));
        QTRY_COMPARE(pixel(m_app.window(), { 70, 15 }), QColor("green"));
        QTRY_COMPARE(pixel(m_app.window(), { 70, 25 }), QColor("blue"));
    }

    // API-004
    void severalSizesInARow()
    {
        QVERIFY(m_app.show({ 50, 50 }, { { "animated", true } }));
        for (int i = 0; i < 40; ++i)
            m_app.showPlatformView(s_type, { 50 + i * 5, 50 + i * 5 }, { { "animated", true } });
        QTRY_COMPARE(m_app.item()->size(), QSizeF(245, 245));
        QTRY_COMPARE(pixel(m_app.window(), { 235, 115 }), QColor("green"));
        QTRY_COMPARE(pixel(m_app.window(), { 235, 130 }), QColor("blue"));
    }

    // API-004
    void devicePixelRatioChange()
    {
        QVERIFY(m_app.show({ 100, 50 }));
        QTRY_COMPARE(pixel(m_app.window(), { 90, 10 }), QColor("green"));
        const qreal oldRatio = m_app.item()->window()->effectiveDevicePixelRatio();

        const auto restore = qScopeGuard([this] { setScreenFactor(1); });
        setScreenFactor(2);
        QTRY_COMPARE(m_app.item()->window()->effectiveDevicePixelRatio(), oldRatio * 2);
        QTRY_COMPARE(pixel(m_app.window(), { 90, 40 }), QColor("blue"));
        QCOMPARE(m_app.item()->size(), QSizeF(100, 50));
    }

    // API-004
    void click_data()
    {
        QTest::addColumn<Qt::MouseButton>("button");

        QTest::newRow("left") << Qt::LeftButton;
        QTest::newRow("right") << Qt::RightButton;
        QTest::newRow("middle") << Qt::MiddleButton;
    }

    // API-004
    void click()
    {
        QFETCH(Qt::MouseButton, button);

        QVERIFY(m_app.show({ 200, 100 }));
        QTest::mouseClick(&m_app.window(), button, {}, { 30, 20 });
        QTRY_COMPARE(m_app.log("mouseLog"), QString("press %1 30,20;release;click;").arg(int(button)));
    }

    // API-004
    void doubleClick()
    {
        QVERIFY(m_app.show({ 200, 100 }));
        QTest::mouseDClick(&m_app.window(), Qt::LeftButton, {}, { 30, 20 });
        QTRY_COMPARE(m_app.log("mouseLog"), "press 1 30,20;release;click;press 1 30,20;doubleclick;release;");
    }

    // API-004
    void drag()
    {
        QVERIFY(m_app.show({ 200, 200 }));
        QWindow *window = &m_app.window();
        auto flickable = m_app.item()->property("flickable").value<QQuickItem *>();
        QTest::mousePress(window, Qt::LeftButton, {}, { 150, 190 });
        for (int y : { 160, 150, 140 }) {
            QTest::mouseMove(window, { 150, y });
            QTRY_COMPARE(pointerPos(), QPointF(150, y));
        }
        QVERIFY(flickable->property("dragging").toBool());
        const qreal contentY = flickable->property("contentY").toReal();
        QTest::mouseMove(window, { 150, 110 });
        QTRY_COMPARE(flickable->property("contentY").toReal(), contentY + 30);
        QTest::mouseRelease(window, Qt::LeftButton, {}, { 150, 110 });

        // Flutter's list didn't move
        QCOMPARE(m_app.scrollOffset(), 0);
        QCOMPARE(m_app.log("mouseLog"), "");
    }

    // API-004
    void touch()
    {
        QVERIFY(m_app.show({ 200, 100 }));
        sendTouch(0, 0, { { 0, { 20, 70 } } });
        QCOMPARE(m_app.log("touchLog"), "press 1 20,20;");
        sendTouch(5 | 1 << 8, 10, { { 0, { 20, 70 } }, { 1, { 60, 80 } } });
        QCOMPARE(m_app.log("touchLog"), "press 1 20,20;press 1 60,30;");
        sendTouch(6, 20, { { 0, { 20, 70 } }, { 1, { 60, 80 } } });
        sendTouch(1, 30, { { 1, { 60, 80 } } });
        QCOMPARE(m_app.log("touchLog"), "press 1 20,20;press 1 60,30;release 1;release 1;");

        // A new sequence, on an item that only handles the mouse
        sendTouch(0, 1000, { { 0, { 30, 20 } } });
        sendTouch(1, 1010, { { 0, { 30, 20 } } });
        QCOMPARE(m_app.log("mouseLog"), "press 1 30,20;release;click;");
    }

    // API-004
    void touchDrag()
    {
        QVERIFY(m_app.show({ 200, 200 }));
        auto flickable = m_app.item()->property("flickable").value<QQuickItem *>();
        sendTouch(0, 0, { { 0, { 150, 190 } } });
        // One by one, as QtQuick merges the moves in each frame, and the content only follows once the drag is recognized
        for (int y : { 160, 150, 140 }) {
            sendTouch(2, 200 - y, { { 0, QPointF(150, y) } });
            QTRY_COMPARE(pointerPos(), QPointF(150, y));
        }
        QVERIFY(flickable->property("dragging").toBool());
        const qreal contentY = flickable->property("contentY").toReal();
        sendTouch(2, 90, { { 0, { 150, 110 } } });
        QTRY_COMPARE(flickable->property("contentY").toReal(), contentY + 30);
        sendTouch(1, 200, { { 0, { 150, 110 } } });
    }

    // API-004
    void cancel()
    {
        QVERIFY(m_app.show({ 200, 100 }));
        sendTouch(0, 0, { { 0, { 20, 70 } } });
        sendTouch(3, 10, { { 0, { 20, 70 } } });
        QCOMPARE(m_app.log("touchLog"), "press 1 20,20;cancel 1;");

        sendTouch(0, 20, { { 0, { 30, 20 } } }, s_mouseSource);
        sendTouch(3, 30, { { 0, { 30, 20 } } }, s_mouseSource);
        QCOMPARE(m_app.log("mouseLog"), "press 1 30,20;cancel;");

        // Both still work
        sendTouch(0, 1000, { { 0, { 20, 70 } } });
        QVERIFY(m_app.log("touchLog").endsWith("cancel 1;press 1 20,20;"));
        sendTouch(1, 1010, { { 0, { 20, 70 } } });
        QTest::mouseClick(&m_app.window(), Qt::LeftButton, {}, { 30, 20 });
        QTRY_VERIFY(m_app.log("mouseLog").endsWith("cancel;press 1 30,20;release;click;"));
    }

    // API-004
    void scrolling()
    {
        QVERIFY(m_app.show({ 200, 100 }));
        QTRY_COMPARE(pixel(m_app.window(), { 100, 10 }), QColor("green"));

        // By half of the view, whose bottom is now at the top
        const auto wheel = [this](int delta) {
            QWheelEvent ev({ 30, 200 }, m_app.window().mapToGlobal(QPointF(30, 200)), {}, { 0, delta }, {}, {}, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&m_app.window(), &ev);
        };
        wheel(-120);
        QTRY_COMPARE(m_app.scrollOffset(), 53);
        QTRY_COMPARE(pixel(m_app.window(), { 100, 10 }), QColor("blue"));
        QTest::mouseClick(&m_app.window(), Qt::LeftButton, {}, { 150, 20 });
        QCOMPARE(m_app.log("mouseLog"), "");

        // Flutter disposes what's far away, and creates it again
        const auto count = m_app.platformViews().size();
        wheel(-1200);
        QTRY_VERIFY(!m_app.item());
        wheel(1320);
        QTRY_COMPARE(m_app.platformViews().size(), count + 1);
        QTRY_COMPARE(pixel(m_app.window(), { 100, 10 }), QColor("green"));
    }

    // API-004
    void dispose()
    {
        for (int i = 0; i < 5; ++i) {
            QVERIFY(m_app.show({ 200, 100 }, { { "animated", true } }));
            QTRY_COMPARE(pixel(m_app.window(), { 10, 10 }), QColor("green"));
            const QPointer scene = m_app.item()->window();
            m_app.hidePlatformView();
            QTRY_VERIFY(!m_app.item());
            QTRY_VERIFY(!scene);
        }
    }

    // API-004
    void repaintsOnlyWhenNeeded()
    {
        int frames = 0;
        QVERIFY(m_app.show({ 200, 100 }));
        connect(m_app.item()->window(), &QQuickWindow::afterRendering, this, [&frames] { ++frames; });
        QTest::qWait(200);
        frames = 0;
        QTest::qWait(300);
        QCOMPARE(frames, 0);

        m_app.item()->setProperty("animated", true);
        QTRY_VERIFY(frames > 10);
        m_app.item()->setProperty("animated", false);
        m_app.hidePlatformView();
        QTRY_VERIFY(!m_app.item());

        // Created, but not shown by any widget
        QCOMPARE(invoke("create", createArgs(1000)).toInt(-1) > 0, true);
        connect(m_app.item()->window(), &QQuickWindow::afterRendering, this, [&frames] { ++frames; });
        m_app.item()->setProperty("animated", true);
        frames = 0;
        QTest::qWait(300);
        QCOMPARE(frames, 0);
        invoke("dispose", QJsonObject { { "id", 1000 }, { "hybrid", false } });
        QVERIFY(!m_app.item());
    }

    // API-004
    void sameIdAgain()
    {
        // Like after a hot restart
        QVERIFY(invoke("create", createArgs(1000)).isDouble());
        const QPointer first = m_app.item();
        QVERIFY(invoke("create", createArgs(1000)).isDouble());
        QVERIFY(!first);
        QVERIFY(m_app.item());
        invoke("dispose", QJsonObject { { "id", 1000 } });
    }

    void errors_data()
    {
        QTest::addColumn<QString>("method");
        QTest::addColumn<QJsonValue>("args");
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("warning");

        const auto with = [](const QString &key, const QJsonValue &value) {
            auto args = createArgs(1000);
            args[key] = value;
            return QJsonValue(args);
        };
        QTest::newRow("unknown-type") << "create" << with("viewType", "other") << "Unknown View Type" << "";
        QTest::newRow("missing-file") << "create" << with("viewType", "missing") << "Creation Failed" << "Could not load";
        QTest::newRow("not-an-item") << "create" << with("viewType", "not-an-item") << "Creation Failed" << "The root isn't an Item";
        QTest::newRow("hybrid") << "create" << with("hybrid", true) << "Unsupported" << "";
        QTest::newRow("no-size") << "create" << with("width", 0) << "Bad Arguments" << "";
        QTest::newRow("no-arguments") << "create" << QJsonValue() << "Bad Arguments" << "";
        QTest::newRow("resize-unknown-view") << "resize" << with("id", 2000) << "Bad Arguments" << "";
        QTest::newRow("short-touch") << "touch" << QJsonValue(QJsonArray { 1, 2 }) << "Bad Arguments" << "";
    }

    // API-004
    void errors()
    {
        QFETCH(QString, method);
        QFETCH(QJsonValue, args);
        QFETCH(QString, error);
        QFETCH(QString, warning);

        if (!warning.isEmpty())
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("QmlPlatformView: " + warning));
        QCOMPARE(invoke(method, args)["error"].toString(), error);
        QVERIFY(!m_app.item());
    }

    // API-004
    void insideFlutterItem()
    {
        PlatformViewApp app;
        QVERIFY(app.run(Feature::Offscreen));
        QQuickWindow window;
        window.resize(700, 700);
        FlutterItem flutterItem(window.contentItem());
        flutterItem.setY(50);
        flutterItem.setSize({ 700, 650 });
        flutterItem.setFlutterWindow(&app.window());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);

        QVERIFY(app.show({ 200, 100 }));
        const auto pixelAt = [&window](QPoint pos) {
            return window.grabWindow().pixelColor(pos * window.devicePixelRatio());
        };
        QTRY_COMPARE(pixelAt({ 100, 60 }), QColor("green"));
        QTRY_COMPARE(pixelAt({ 100, 140 }), QColor("blue"));

        // Both scenes have their own grabs
        QTest::mousePress(&window, Qt::LeftButton, {}, { 30, 70 });
        QTRY_COMPARE(app.log("mouseLog"), "press 1 30,20;");
        QTest::mouseMove(&window, { 40, 80 });
        QTRY_COMPARE(app.log("mouseLog"), "press 1 30,20;move;");
        QTest::mouseRelease(&window, Qt::LeftButton, {}, { 40, 80 });
        QTRY_COMPARE(app.log("mouseLog"), "press 1 30,20;move;release;click;");
    }

    // API-004
    void shutdownWhileShown()
    {
        QPointer<QQuickWindow> scene;
        {
            PlatformViewApp app;
            QVERIFY(app.run({}));
            QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
            QVERIFY(app.show({ 200, 100 }, { { "animated", true } }));
            QTRY_COMPARE(pixel(app.window(), { 10, 10 }), QColor("green"));
            scene = app.item()->window();
        }
        QVERIFY(!scene);
    }

private:
    static constexpr int s_touchSource = 4098;
    static constexpr int s_mouseSource = 8194;

    static QJsonObject createArgs(int id)
    {
        return { { "id", id }, { "viewType", s_type }, { "width", 100 }, { "height", 100 }, { "direction", 0 } };
    }

    QJsonValue invoke(const QString &method, const QJsonValue &args)
    {
        return m_app.invokeAndWait("flutter/platform_views", method, args);
    }

    /// The same message as AndroidViewController.sendMotionEvent(), as the embedder doesn't send touches to Flutter
    void sendTouch(int action, int time, const QList<std::pair<int, QPointF>> &points, int source = s_touchSource)
    {
        QJsonArray properties;
        QJsonArray coords;
        for (const auto &[id, pos] : points) {
            properties << QJsonArray { id, 1 };
            coords << QJsonArray { 0, 1, 0, 0, 0, 0, 0, pos.x(), pos.y() };
        }
        invoke("touch", QJsonArray { qint64(m_app.platformViews().last()), 0, 5000 + time, action, points.size(), properties, coords, 0, 0, 1, 1, 0, 0, source, 0, 0 });
    }

    /// The last position the scrollable part of the view got
    QPointF pointerPos() const
    {
        return m_app.item()->property("pointerPos").toPointF();
    }

    /// Like when the user changes the scale in the desktop settings
    void setScreenFactor(qreal factor)
    {
        QScreen *screen = m_app.window().screen();
        QHighDpiScaling::setScreenFactor(screen, factor);
        const qreal dpi = screen->logicalDotsPerInch();
        QWindowSystemInterface::handleScreenLogicalDotsPerInchChange(screen, dpi, dpi);
        QCoreApplication::processEvents();
    }

    static QColor pixel(FlutterWindow &window, QPoint pos)
    {
        const QImage image = window.screen()->grabWindow(window.winId()).toImage();
        return image.pixelColor((QPointF(pos) * window.devicePixelRatio()).toPoint());
    }

    PlatformViewApp m_app;
};

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    return runFlutterTest<TestPlatformView>(argc, argv);
}

#include "tst_platformview.moc"
