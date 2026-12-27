/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include "Embedder.h"
#include "FlutterWindow.h"

#include "flutter/encodable_value.h"
#include <flutter/method_channel.h>
#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QInputMethodQueryEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSemaphore>
#include <QSet>
#include <QTest>
#include <QTimer>
#include <qpa/qwindowsysteminterface.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

/// Runs button_app, which shows one button per view
class ButtonApp
{
public:
    struct Key
    {
        QString type;
        qint64 physical;
        qint64 logical;
        std::chrono::microseconds timestamp;
        QString character;
    };

    struct Pointer
    {
        QString type;
        FlutterViewId view;
        QPointF pos;
        QList<double> values;
    };

    struct NativeKey
    {
        int qtKey;
        quint32 scanCode;
        quint32 keysym;
        QString text;
    };

    struct Text
    {
        QString text;
        int selectionBase = -1;
        int selectionExtent = -1;
        int composingStart = -1;
        int composingEnd = -1;
        bool operator==(const Text &) const = default;
    };

    /// In the order they appear, from the top
    enum class Field {
        Single,
        Multiline,
        Password,
        Delta
    };

    std::function<void(KDAB::Embedder &)> beforeRun;

    /// Called while Dart waits for the reply to its platform message
    std::function<void()> onClicked;

    bool run(KDAB::Embedder::Features features)
    {
        if (qEnvironmentVariableIsSet("SEPARATE_UI_THREAD"))
            features |= KDAB::Embedder::Feature::SeparateUiThread;
        m_embedder = std::make_unique<KDAB::Embedder>(features);
        if (beforeRun)
            beforeRun(*m_embedder);

        flutter::MethodChannel<> channel(m_embedder->binaryMessenger(),
                                         "qtembedder.kdab.com/buttonTest",
                                         &flutter::StandardMethodCodec::GetInstance());
        channel.SetMethodCallHandler([this](const flutter::MethodCall<> &call,
                                            std::unique_ptr<flutter::MethodResult<>> result) {
            if (call.method_name() == "key") {
                const auto &args = std::get<flutter::EncodableList>(*call.arguments());
                m_keys << Key { QString::fromStdString(std::get<std::string>(args[0])), args[1].LongValue(), args[2].LongValue(),
                                std::chrono::microseconds(args[3].LongValue()),
                                QString::fromStdString(std::get<std::string>(args[4])) };
                result->Success();
                return;
            }

            if (call.method_name() == "text") {
                const auto &args = std::get<flutter::EncodableList>(*call.arguments());
                const auto number = [&args](size_t i) { return int(args[i].LongValue()); };
                m_texts[QString::fromStdString(std::get<std::string>(args[0]))] = {
                    QString::fromStdString(std::get<std::string>(args[1])), number(2), number(3), number(4), number(5)
                };
                result->Success();
                return;
            }

            if (call.method_name() == "pointer") {
                const auto &args = std::get<flutter::EncodableList>(*call.arguments());
                QList<double> values;
                for (const auto &value : std::get<flutter::EncodableList>(args[2]))
                    values << std::get<double>(value);
                const double x = values.takeFirst();
                const QPointF pos(x, values.takeFirst());
                m_pointers << Pointer { QString::fromStdString(std::get<std::string>(args[0])), args[1].LongValue(), pos, values };
                result->Success();
                return;
            }

            if (call.method_name() == "scrollOffset") {
                m_scrollOffset = std::get<double>(*call.arguments());
                result->Success();
                return;
            }

            if (call.method_name() == "submitted") {
                const auto &args = std::get<flutter::EncodableList>(*call.arguments());
                m_submitted << QString::fromStdString(std::get<std::string>(args[1]));
                result->Success();
                return;
            }

            if (call.method_name() == "delta") {
                m_deltas << QString::fromStdString(std::get<std::string>(*call.arguments()));
                result->Success();
                return;
            }

            if (call.method_name() == "lifecycle") {
                m_lifecycle << QString::fromStdString(std::get<std::string>(*call.arguments()));
                result->Success();
                return;
            }

            if (call.method_name() == "viewFocus") {
                m_viewFocus << QString::fromStdString(std::get<std::string>(*call.arguments()));
                result->Success();
                return;
            }

            if (call.method_name() == "event") {
                m_events << QString::fromStdString(std::get<std::string>(*call.arguments()));
                result->Success();
                return;
            }

            if (call.method_name() == "exitRequested") {
                ++m_exitRequests;
                result->Success(flutter::EncodableValue(m_allowExit));
                return;
            }

            const int64_t arg = call.arguments()->LongValue();
            if (call.method_name() == "ready")
                m_ready.insert(arg);
            else if (call.method_name() == "clicked") {
                ++m_clicks[arg];
                if (onClicked)
                    onClicked();
            } else if (call.method_name() == "pointerDown") {
                m_lastPointerDown = std::chrono::microseconds(arg);
                m_keysBeforePointerDown = int(m_keys.size());
            } else if (call.method_name() == "buttons")
                m_buttons << int(arg);
            result->Success();
        });

        std::string arg0 = "button_app";
        std::string impeller = "--enable-impeller=true";
        const bool useImpeller = features & KDAB::Embedder::Feature::Impeller;
        char *argv[] = { arg0.data(), useImpeller ? impeller.data() : nullptr, nullptr };
        return m_embedder->runFlutter(useImpeller ? 2 : 1, argv, BUTTON_APP_DIR, FLUTTER_ICUDTL);
    }

    /// Makes the app call a method of one of Flutter's own channels
    void invoke(const std::string &channelName, const QString &method, const QJsonValue &args,
                std::function<void(const QJsonValue &)> onResult = {})
    {
        // QJsonDocument can't hold a plain value
        QByteArray json = QJsonDocument(QJsonArray { args }).toJson(QJsonDocument::Compact);
        json = json.mid(1, json.size() - 2);

        flutter::MethodChannel<> channel(m_embedder->binaryMessenger(),
                                         "qtembedder.kdab.com/buttonTest",
                                         &flutter::StandardMethodCodec::GetInstance());
        channel.InvokeMethod(
            channelName,
            std::make_unique<flutter::EncodableValue>(flutter::EncodableList { flutter::EncodableValue(method.toStdString()), flutter::EncodableValue(json.toStdString()) }),
            std::make_unique<flutter::MethodResultFunctions<>>(
                [onResult](const flutter::EncodableValue *result) {
                    const auto json = QByteArray::fromStdString(std::get<std::string>(*result));
                    if (onResult)
                        onResult(QJsonDocument::fromJson('[' + json + ']')[0]);
                },
                nullptr, nullptr));
    }

    /// Like invoke(), but waits for the result. Returns QJsonValue::Undefined if there's none.
    QJsonValue invokeAndWait(const std::string &channelName, const QString &method, const QJsonValue &args = {}, int timeout = 5000)
    {
        auto result = std::make_shared<QJsonValue>(QJsonValue::Undefined);
        invoke(channelName, method, args, [result](const QJsonValue &value) { *result = value; });
        (void)QTest::qWaitFor([&] { return !result->isUndefined(); }, timeout);
        return *result;
    }

    /// Makes the app focus a text field on its own, without a click
    void requestTextFocus()
    {
        invokeAndWait("focusTextField", {});
    }

    /// The size of the view in Dart, in physical pixels
    QSize viewSize(FlutterViewId view)
    {
        const QJsonValue size = invokeAndWait("viewSize", {}, qint64(view));
        return { size[0].toInt(), size[1].toInt() };
    }

    /// Waits until the framework built a frame, which isn't necessarily shown yet
    void waitForFrame(int timeout = 5000)
    {
        invokeAndWait("waitForFrame", {}, {}, timeout);
    }

    /// Calls the function while the raster thread is busy and has two frames waiting
    void withQueuedFrames(const std::function<void()> &function)
    {
        waitForFrame();
        waitForRasterThread();

        QSemaphore semaphore;
        FlutterEnginePostRenderThreadTask(m_embedder->engine(), [](void *semaphore) {
            static_cast<QSemaphore *>(semaphore)->acquire();
        }, &semaphore);
        waitForFrame();
        waitForFrame(500); // It never comes if another one was already waiting
        function();
        invokeAndWait("mapToNativeWindow", {}, QJsonArray { 0, 0, 0 }); // So that it reached the UI thread
        semaphore.release();
        waitForRasterThread();
    }

    /// The engine does this if only a texture changed. The texture doesn't have to exist.
    void redrawLastFrames()
    {
        for (int i = 0; i < 10; ++i) {
            FlutterEngineMarkExternalTextureFrameAvailable(m_embedder->engine(), 1);
            QTest::qWait(20);
        }
    }

    void waitForRasterThread()
    {
        QSemaphore semaphore;
        FlutterEnginePostRenderThreadTask(m_embedder->engine(), [](void *semaphore) {
            static_cast<QSemaphore *>(semaphore)->release();
        }, &semaphore);
        while (!semaphore.tryAcquire())
            QTest::qWait(10);
    }

    /// Makes Dart call QtEmbedderMapToNativeWindow(). Returns the window, x and y.
    QJsonValue mapToNativeWindow(FlutterViewId view, QPointF pos)
    {
        return invokeAndWait("mapToNativeWindow", {}, QJsonArray { qint64(view), pos.x(), pos.y() });
    }

    /// Shows an external texture in a 64x64 square on the right, in all views
    void showTexture(int64_t id)
    {
        invokeAndWait("showTexture", {}, qint64(id));
    }

    /// The focus events the framework dispatched, as "<view> <state> <direction>"
    QStringList viewFocus() const
    {
        return m_viewFocus;
    }

    void resetViewFocus()
    {
        m_viewFocus.clear();
    }

    /// The lifecycle states the app went through, starting with the one it had when it was built
    QStringList lifecycle() const
    {
        return m_lifecycle;
    }

    void resetLifecycle()
    {
        m_lifecycle.clear();
    }

    /// What Dart got from the event channel
    QStringList events() const
    {
        return m_events;
    }

    void resetEvents()
    {
        m_events.clear();
    }

    /// How many times the app was asked if it can exit
    int exitRequests() const
    {
        return m_exitRequests;
    }

    void setAllowExit(bool allow)
    {
        m_allowExit = allow;
    }

    KDAB::Embedder &embedder() const
    {
        return *m_embedder;
    }

    bool isReady(FlutterViewId id) const
    {
        return m_ready.contains(id);
    }

    int clicks(FlutterViewId id) const
    {
        return m_clicks.value(id);
    }

    /// The timestamp Flutter got in the last pointer down event
    std::optional<std::chrono::microseconds> lastPointerDown() const
    {
        return m_lastPointerDown;
    }

    /// How many of keys() Flutter got before the last pointer down event
    int keysBeforePointerDown() const
    {
        return m_keysBeforePointerDown;
    }

    /// The pressed buttons in each pointer down, move and up event Flutter got
    QList<int> buttons() const
    {
        return m_buttons;
    }

    /// The key events the framework dispatched
    QList<Key> keys() const
    {
        return m_keys;
    }

    void resetKeys()
    {
        m_keys.clear();
    }

    void resetClicks()
    {
        m_buttons.clear();
        m_clicks.clear();
        m_lastPointerDown.reset();
    }

    Text text(Field field, FlutterViewId id = 0) const
    {
        static const char *const names[] = { "single", "multiline", "password", "delta" };
        return m_texts.value(names[int(field)] + QString::number(id));
    }

    /// The pointer events with the given types, or all of them
    QList<Pointer> pointers(const QStringList &types = {}) const
    {
        QList<Pointer> result;
        for (const auto &pointer : m_pointers) {
            if (types.isEmpty() || types.contains(pointer.type))
                result << pointer;
        }
        return result;
    }

    void resetPointers()
    {
        m_pointers.clear();
    }

    /// How much the list at the bottom is scrolled
    double scrollOffset() const
    {
        return m_scrollOffset;
    }

    static QPoint listCenter(const QWindow &window)
    {
        return { window.width() / 2, window.height() - 50 };
    }

    QStringList submitted() const
    {
        return m_submitted;
    }

    QStringList deltas() const
    {
        return m_deltas;
    }

    static QPoint fieldCenter(const QWindow &window, Field field)
    {
        return { window.width() / 2, 36 * int(field) + 18 };
    }

    /// Clicks the field and waits until it's ready for text. No other field can have focus already.
    static bool focusField(QWindow &window, Field field)
    {
        click(window, fieldCenter(window, field));
        return QTest::qWaitFor([&window] { return hasTextFocus(window); });
    }

    /// Returns whether a text field of this window is ready for text
    static bool hasTextFocus(QWindow &window)
    {
        QInputMethodQueryEvent query(Qt::ImEnabled);
        QCoreApplication::sendEvent(&window, &query);
        return query.value(Qt::ImEnabled).toBool();
    }

    /// QTest::keyClick() doesn't set the native codes
    static void sendKey(QWindow &window, QEvent::Type type, const NativeKey &key, Qt::KeyboardModifiers modifiers = {},
                        bool autoRepeat = false)
    {
        QWindowSystemInterface::handleExtendedKeyEvent(&window, type, key.qtKey, modifiers, key.scanCode, key.keysym, 0,
                                                       key.text, autoRepeat);
        // QTest doesn't use the queue, so its clicks would overtake the key
        QWindowSystemInterface::flushWindowSystemEvents();
    }

    /// Whether the process has a thread with this name
    static bool hasThread(const QByteArray &name)
    {
        const QDir tasks("/proc/self/task");
        const QStringList ids = tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        return std::any_of(ids.cbegin(), ids.cend(), [&](const QString &id) {
            QFile comm(tasks.filePath(id + "/comm"));
            return comm.open(QIODevice::ReadOnly) && comm.readAll().trimmed() == name;
        });
    }

    static QPoint center(const QWindow &window)
    {
        return QRect({}, window.size()).center();
    }

    static void click(QWindow &window, QPoint pos)
    {
        QTest::mouseClick(&window, Qt::LeftButton, {}, pos);
    }

private:
    std::unique_ptr<KDAB::Embedder> m_embedder;
    QSet<FlutterViewId> m_ready;
    QHash<FlutterViewId, int> m_clicks;
    std::optional<std::chrono::microseconds> m_lastPointerDown;
    int m_keysBeforePointerDown = 0;
    QList<int> m_buttons;
    QList<Key> m_keys;
    QHash<QString, Text> m_texts;
    QStringList m_submitted;
    QStringList m_deltas;
    QList<Pointer> m_pointers;
    double m_scrollOffset = 0;
    QStringList m_viewFocus;
    QStringList m_lifecycle;
    QStringList m_events;
    int m_exitRequests = 0;
    bool m_allowExit = true;
};

/// For QCOMPARE
inline char *toString(const ButtonApp::Text &text)
{
    return QTest::toString(QString("\"%1\" selection=%2,%3 composing=%4,%5")
                               .arg(text.text)
                               .arg(text.selectionBase)
                               .arg(text.selectionExtent)
                               .arg(text.composingStart)
                               .arg(text.composingEnd));
}

inline constexpr int s_stillRunning = 99;

/// Returns s_stillRunning if nothing exits the application
inline int execApp()
{
    QTimer timeout;
    timeout.callOnTimeout([] { QCoreApplication::exit(s_stillRunning); });
    timeout.start(1500);
    return QCoreApplication::exec();
}

template<typename Test, typename Application = QApplication>
int runFlutterTest(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication::setAttribute(Qt::AA_DontCheckOpenGLContextThreadAffinity);
    QSurfaceFormat::setDefaultFormat(KDAB::Embedder::surfaceFormat({}));

    Application app(argc, argv);
    Test test;
    return QTest::qExec(&test, argc, argv);
}
