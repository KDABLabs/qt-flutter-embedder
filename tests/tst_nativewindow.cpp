/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"
#include "FlutterItem.h"
#include "FlutterWidget.h"

#include <QElapsedTimer>
#include <QQuickWindow>
#include <private/qhighdpiscaling_p.h>

using namespace KDAB;
using Feature = Embedder::Feature;

/// Dart asks where the views are, through dart:ffi
class TestNativeWindow : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    // API-010
    void topLevels()
    {
        ButtonApp app;
        QVERIFY(app.run(Feature::MultiWindow));
        FlutterWindow &second = *app.embedder().addWindow();
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0) && app.isReady(second.id()), 30000);

        QCOMPARE(app.mapToNativeWindow(0, { 10, 20 }), position(app.embedder().mainWindow(), 10, 20));
        QCOMPARE(app.mapToNativeWindow(second.id(), { 30, 40 }), position(second, 30, 40));
        QCOMPARE(app.mapToNativeWindow(second.id() + 1, { 10, 20 }), notShown());

        app.embedder().mainWindow().hide();
        QCOMPARE(app.mapToNativeWindow(0, { 10, 20 }), notShown());
        QCOMPARE(app.mapToNativeWindow(second.id(), { 30, 40 }), position(second, 30, 40));
    }

    // API-010
    void insideAWidget()
    {
        ButtonApp app;
        QVERIFY(app.run(Feature::Embedded));
        FlutterWindow &view = app.embedder().mainWindow();
        FlutterWidget widget(view);
        widget.setContentsMargins(30, 40, 0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        QCOMPARE(app.mapToNativeWindow(0, { 10, 20 }), notShown());

        widget.show();
        QVERIFY(QTest::qWaitForWindowExposed(&widget));
        QVERIFY(view.winId() != widget.winId());
        QCOMPARE(app.mapToNativeWindow(0, { 10, 20 }), position(view, 10, 20));
    }

    // API-010
    void insideAnItem()
    {
        QHighDpiScaling::setScreenFactor(QGuiApplication::primaryScreen(), 2);
        const auto restore = qScopeGuard([] { QHighDpiScaling::setScreenFactor(QGuiApplication::primaryScreen(), 1); });

        ButtonApp app;
        QVERIFY(app.run(Feature::Offscreen));
        QQuickWindow window;
        window.resize(500, 300);
        FlutterItem item(window.contentItem());
        item.setPosition({ 100, 50 });
        item.setSize({ 200, 100 });
        item.setFlutterWindow(&app.embedder().mainWindow());
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        QCOMPARE(app.mapToNativeWindow(0, { 20, 40 }), notShown());

        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.devicePixelRatio(), 2);
        QCOMPARE(app.mapToNativeWindow(0, { 20, 40 }), position(window, 220, 140));

        item.setRotation(180);
        QCOMPARE(app.mapToNativeWindow(0, { 20, 40 }), position(window, 580, 260));

        item.setVisible(false);
        QCOMPARE(app.mapToNativeWindow(0, { 20, 40 }), notShown());
    }

    // API-010
    void severalEmbedders()
    {
        ButtonApp first;
        QVERIFY(first.run({}));
        ButtonApp second;
        QVERIFY(second.run({}));
        QTRY_VERIFY_WITH_TIMEOUT(first.isReady(0) && second.isReady(0), 30000);

        QCOMPARE(first.mapToNativeWindow(0, { 1, 2 }), position(first.embedder().mainWindow(), 1, 2));
        QCOMPARE(second.mapToNativeWindow(0, { 1, 2 }), position(second.embedder().mainWindow(), 1, 2));
    }

    // API-010
    void whileShuttingDown()
    {
        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run({}));
        QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);

        // Without returning to the event loop, so Dart asks while the main thread waits for it
        app->invoke("mapToNativeWindow", {}, QJsonArray { 0, 1, 2 });
        QTest::qSleep(200);
        QElapsedTimer timer;
        timer.start();
        app.reset();
        QVERIFY(timer.elapsed() < 5000);
    }

private:
    static QJsonValue position(const QWindow &window, double x, double y)
    {
        return QJsonArray { qint64(window.winId()), x, y };
    }

    static QJsonValue notShown()
    {
        return QJsonArray { 0, 0, 0 };
    }
};

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    return runFlutterTest<TestNativeWindow>(argc, argv);
}

#include "tst_nativewindow.moc"
