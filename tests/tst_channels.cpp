/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <flutter/event_channel.h>
#include <flutter/event_stream_handler_functions.h>

using namespace KDAB;
using flutter::EncodableList;
using flutter::EncodableMap;
using flutter::EncodableValue;

Q_DECLARE_METATYPE(flutter::EncodableValue)

/// Calls Dart, which is the less tested direction
class TestChannels : public QObject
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
        m_app.resetEvents();
    }

    void echo_data()
    {
        QTest::addColumn<EncodableValue>("value");

        QTest::newRow("null") << EncodableValue();
        QTest::newRow("bool") << EncodableValue(true);
        QTest::newRow("int32") << EncodableValue(-42);
        QTest::newRow("int64") << EncodableValue(std::numeric_limits<int64_t>::min());
        QTest::newRow("double") << EncodableValue(0.1);
        QTest::newRow("string") << EncodableValue("Olá 😀");
        QTest::newRow("empty-string") << EncodableValue("");
        QTest::newRow("uint8-list") << EncodableValue(std::vector<uint8_t> { 0, 1, 255 });
        QTest::newRow("int32-list") << EncodableValue(std::vector<int32_t> { -1, 2 });
        QTest::newRow("int64-list") << EncodableValue(std::vector<int64_t> { -1, 2 });
        QTest::newRow("float-list") << EncodableValue(std::vector<float> { 0.1F, 2 });
        QTest::newRow("double-list") << EncodableValue(std::vector<double> { 0.1, 2 });
        QTest::newRow("nested") << EncodableValue(EncodableMap {
            { EncodableValue("list"), EncodableValue(EncodableList { EncodableValue(1), EncodableValue("two"), EncodableValue() }) },
            { EncodableValue(3), EncodableValue(EncodableMap {}) },
        });
        QTest::newRow("large") << EncodableValue(std::vector<uint8_t>(5'000'000, 7));
    }

    // API-002
    void echo()
    {
        QFETCH(EncodableValue, value);
        const Reply reply = callAndWait(m_app, "echo", value);
        QCOMPARE(reply.type, "success");
        QVERIFY(reply.value == value);
    }

    // API-002
    void errors()
    {
        const Reply platformException = callAndWait(m_app, "platformException", EncodableValue(42));
        QCOMPARE(platformException.type, "error CODE message");
        QVERIFY(platformException.value == EncodableValue(42));

        QCOMPARE(callAndWait(m_app, "otherException").type, "error error FormatException: message");
        QCOMPARE(callAndWait(m_app, "doesNotExist").type, "not implemented");
    }

    // API-002
    void keepsTheOrder()
    {
        QList<int> replies;
        QList<int> expected;
        for (int i = 0; i < 100; ++i) {
            expected << i;
            call(m_app, "echo", EncodableValue(i), [&replies](const Reply &reply) { replies << std::get<int>(reply.value); });
        }
        QTRY_COMPARE(replies, expected);
    }

    // API-001
    // API-002
    void insideAHandler()
    {
        Reply reply;
        m_app.onClicked = [this, &reply] { reply = callAndWait(m_app, "echo", EncodableValue(1)); };
        const auto cleanup = qScopeGuard([this] { m_app.onClicked = nullptr; });
        FlutterWindow &window = m_app.embedder().mainWindow();
        ButtonApp::click(window, ButtonApp::center(window));
        QTRY_COMPARE(reply.type, "success");
    }

    // API-002
    void withoutAReply()
    {
        channel(m_app).InvokeMethod("reportEvent", std::make_unique<EncodableValue>("called"));
        QTRY_COMPARE(m_app.events(), QStringList("called"));
    }

    // API-002
    void rightAfterRunning()
    {
        ButtonApp app;
        QVERIFY(app.run({}));

        QString reply;
        call(app, "echo", EncodableValue(), [&reply](const Reply &r) { reply = r.type; });
        QTRY_COMPARE_WITH_TIMEOUT(reply, "success", 30000);
    }

    void beforeDartHasAHandler_data()
    {
        QTest::addColumn<int>("bufferSize");
        QTest::addColumn<QStringList>("expected");

        QTest::newRow("default-buffer") << 0 << QStringList({ "1 not implemented", "2 not implemented", "3 success" });
        QTest::newRow("larger-buffer") << 3 << QStringList({ "1 success", "2 success", "3 success" });
    }

    // API-002
    void beforeDartHasAHandler()
    {
        QFETCH(int, bufferSize);
        QFETCH(QStringList, expected);

        const std::string name = std::string("qtembedder.kdab.com/") + QTest::currentDataTag();
        if (bufferSize > 0)
            channel(m_app, name).Resize(bufferSize);

        QStringList replies;
        for (const int i : { 1, 2, 3 })
            call(m_app, "echo", EncodableValue(i), [&replies, i](const Reply &reply) { replies << QString::number(i) + ' ' + reply.type; }, name);

        QCOMPARE(callAndWait(m_app, "addHandler", EncodableValue(name)).type, "success");
        QTRY_COMPARE(replies, expected);
    }

    // API-002
    void withoutAnEngine()
    {
        bool replied = false;
        {
            ButtonApp app;
            app.beforeRun = [&](Embedder &) { call(app, "echo", EncodableValue(), [&replied](const Reply &) { replied = true; }); };
            QVERIFY(app.run({}));
            QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);

            call(app, "neverReplies", EncodableValue(), [&replied](const Reply &) { replied = true; });
            QCOMPARE(callAndWait(app, "echo").type, "success");

            app.embedder().mainWindow().close();
            QTRY_VERIFY(!app.embedder().engine());
            call(app, "echo", EncodableValue(), [&replied](const Reply &) { replied = true; });
        }
        QTest::qWait(50);
        QVERIFY(!replied);
    }

    // API-002
    void eventChannel()
    {
        std::unique_ptr<flutter::EventSink<>> sink;
        EncodableValue listenArguments;
        int cancels = 0;
        flutter::EventChannel<> events(m_app.embedder().binaryMessenger(), "qtembedder.kdab.com/events",
                                       &flutter::StandardMethodCodec::GetInstance());
        events.SetStreamHandler(std::make_unique<flutter::StreamHandlerFunctions<>>(
            [&](const EncodableValue *arguments, std::unique_ptr<flutter::EventSink<>> &&newSink) {
                listenArguments = *arguments;
                sink = std::move(newSink);
                return nullptr;
            },
            [&](const EncodableValue *) {
                sink = nullptr;
                ++cancels;
                return nullptr;
            }));
        const auto cleanup = qScopeGuard([&events] { events.SetStreamHandler(nullptr); });

        callAndWait(m_app, "listen", EncodableValue("arguments"));
        QTRY_VERIFY(sink);
        QVERIFY(listenArguments == EncodableValue("arguments"));

        sink->Success(EncodableValue(1));
        sink->Error("CODE", "message", EncodableValue(42));
        sink->Success(EncodableValue("two"));
        QTRY_COMPARE(m_app.events(), QStringList({ "1", "PlatformException(CODE, message, 42, null)", "two" }));

        callAndWait(m_app, "cancel");
        QTRY_COMPARE(cancels, 1);
        QVERIFY(!sink);

        // Dart can listen again
        m_app.resetEvents();
        callAndWait(m_app, "listen", EncodableValue("again"));
        QTRY_VERIFY(sink);
        sink->Success(EncodableValue(3));
        sink->EndOfStream();
        QTRY_COMPARE(m_app.events(), QStringList({ "3", "done" }));
    }

private:
    static constexpr auto s_channelName = "qtembedder.kdab.com/calls";

    struct Reply
    {
        QString type; ///< With the code and message if it's an error
        EncodableValue value; ///< The details if it's an error
    };

    static flutter::MethodChannel<> channel(const ButtonApp &app, const std::string &name = s_channelName)
    {
        return { app.embedder().binaryMessenger(), name, &flutter::StandardMethodCodec::GetInstance() };
    }

    static void call(const ButtonApp &app, const std::string &method, const EncodableValue &arguments,
                     const std::function<void(const Reply &)> &onReply, const std::string &channelName = s_channelName)
    {
        const auto value = [](const EncodableValue *value) { return value ? *value : EncodableValue(); };
        channel(app, channelName).InvokeMethod(
            method, std::make_unique<EncodableValue>(arguments),
            std::make_unique<flutter::MethodResultFunctions<>>(
                [=](const EncodableValue *result) { onReply({ "success", value(result) }); },
                [=](const std::string &code, const std::string &message, const EncodableValue *details) {
                    onReply({ QString("error %1 %2").arg(code.c_str(), message.c_str()), value(details) });
                },
                [=] { onReply({ "not implemented", EncodableValue() }); }));
    }

    static Reply callAndWait(const ButtonApp &app, const std::string &method, const EncodableValue &arguments = EncodableValue())
    {
        auto reply = std::make_shared<Reply>();
        call(app, method, arguments, [reply](const Reply &r) { *reply = r; });
        (void)QTest::qWaitFor([&reply] { return !reply->type.isEmpty(); });
        return *reply;
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestChannels>(argc, argv);
}

#include "tst_channels.moc"
