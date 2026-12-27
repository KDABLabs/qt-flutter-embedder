/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "3rdparty/flutter/glfw_shell.h"
#include "ButtonApp.h"

using namespace KDAB;

struct KDAB::TestAccess
{
    static FlutterDesktopMessengerRef messenger(const Embedder &embedder) { return embedder.m_state->messenger.get(); }
};

class TestShutdown : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void destructorShutsDownEngine_data()
    {
        QTest::addColumn<Embedder::Features>("features");

        QTest::newRow("merged-threads") << Embedder::Features();
        QTest::newRow("separate-ui-thread") << Embedder::Features(Embedder::Feature::SeparateUiThread);
    }

    // API-008
    // API-011
    void destructorShutsDownEngine()
    {
        QFETCH(Embedder::Features, features);

        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run(features));
        QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);
        QCOMPARE(ButtonApp::hasThread("io.flutter.ui"), features.testFlag(Embedder::Feature::SeparateUiThread));
        QVERIFY(ButtonApp::hasThread("io.flutter.io"));

        app.reset();

        // Joined threads stay in /proc for a moment
        QTRY_VERIFY(!ButtonApp::hasThread("io.flutter.ui") && !ButtonApp::hasThread("io.flutter.io"));

        // Tasks the engine had posted must not run anymore
        QTest::qWait(100);
    }

    // API-008
    void replyingToDartAfterShutdown()
    {
        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run({}));
        QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);

        QList<flutter::BinaryReply> replies;
        const char channel[] = "flutter/mousecursor";
        app->embedder().binaryMessenger()->SetMessageHandler(channel, [&replies](const uint8_t *, size_t, const flutter::BinaryReply &reply) {
            replies << reply;
        });
        app->invoke(channel, "first", {});
        app->invoke(channel, "second", {});
        QTRY_COMPARE_GE(replies.size(), 2);

        const std::shared_ptr<FlutterDesktopMessenger> messenger(
            FlutterDesktopMessengerAddRef(TestAccess::messenger(app->embedder())), &FlutterDesktopMessengerRelease);
        QVERIFY(FlutterDesktopMessengerIsAvailable(messenger.get()));

        app->embedder().mainWindow().close();
        QTRY_VERIFY(!app->embedder().engine());
        QEXPECT_FAIL("", "It's still available", Continue);
        QVERIFY(!FlutterDesktopMessengerIsAvailable(messenger.get()));
        replies[0](nullptr, 0);

        app.reset();
        QEXPECT_FAIL("", "The reply would use the destroyed Embedder", Abort);
        QVERIFY(!FlutterDesktopMessengerIsAvailable(messenger.get()));
        replies[1](nullptr, 0);
    }

    // API-009
    void eachEmbedderHasTheImplicitView()
    {
        Embedder first;
        Embedder second;
        QVERIFY(first.mainWindow().id() == 0 && second.mainWindow().id() == 0);
    }
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestShutdown>(argc, argv);
}

#include "tst_shutdown.moc"
