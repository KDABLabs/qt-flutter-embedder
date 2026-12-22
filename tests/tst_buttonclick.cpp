/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "Embedder.h"
#include "FlutterWindow.h"

#include "flutter/encodable_value.h"
#include <flutter/method_channel.h>
#include <flutter/standard_method_codec.h>

#include <QApplication>
#include <QTest>

#include <memory>
#include <string>

using namespace KDAB;

class TestButtonClick : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        m_embedder = std::make_unique<Embedder>(s_features);

        flutter::MethodChannel<> channel(m_embedder->binaryMessenger(),
                                         "qtembedder.kdab.com/buttonTest",
                                         &flutter::StandardMethodCodec::GetInstance());
        channel.SetMethodCallHandler([this](const flutter::MethodCall<> &call,
                                            std::unique_ptr<flutter::MethodResult<>> result) {
            if (call.method_name() == "ready")
                m_ready = true;
            else if (call.method_name() == "clicked")
                ++m_clicks;
            result->Success();
        });

        std::string arg0 = "tst_buttonclick";
        char *argv[] = { arg0.data(), nullptr };
        QVERIFY(m_embedder->runFlutter(1, argv, BUTTON_APP_DIR, FLUTTER_ICUDTL));
        QTRY_VERIFY_WITH_TIMEOUT(m_ready, 30000);
    }

    void init()
    {
        m_clicks = 0;
    }

    void clickButton()
    {
        QTest::mouseClick(&window(), Qt::LeftButton, {}, center());
        QTRY_COMPARE(m_clicks, 1);

        QTest::mouseClick(&window(), Qt::LeftButton, {}, center());
        QTRY_COMPARE(m_clicks, 2);
    }

    void clickOutsideButton()
    {
        QTest::mouseClick(&window(), Qt::LeftButton, {}, QPoint(10, 10));

        // Events are ordered, so once this one arrives the previous one was already handled
        QTest::mouseClick(&window(), Qt::LeftButton, {}, center());
        QTRY_VERIFY(m_clicks > 0);
        QCOMPARE(m_clicks, 1);
    }

    void clickAfterResize()
    {
        const QPoint oldCenter = center();
        window().resize(600, 400);
        QTRY_COMPARE(window().size(), QSize(600, 400));
        QVERIFY(center() != oldCenter);

        QTRY_VERIFY_WITH_TIMEOUT((QTest::mouseClick(&window(), Qt::LeftButton, {}, center()),
                                  QTest::qWait(50), m_clicks > 0),
                                 5000);
    }

    void cleanupTestCase()
    {
        if (m_embedder && m_embedder->engine())
            window().close();
    }

public:
    static constexpr Embedder::Features s_features = {};

private:
    FlutterWindow &window() const
    {
        return m_embedder->mainWindow();
    }

    QPoint center() const
    {
        return QRect({}, window().size()).center();
    }

    std::unique_ptr<Embedder> m_embedder;
    bool m_ready = false;
    int m_clicks = 0;
};

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication::setAttribute(Qt::AA_DontCheckOpenGLContextThreadAffinity);
    QSurfaceFormat::setDefaultFormat(Embedder::surfaceFormat(TestButtonClick::s_features));

    QApplication app(argc, argv);
    TestButtonClick test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_buttonclick.moc"
