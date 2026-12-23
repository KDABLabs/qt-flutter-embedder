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
#include <flutter/standard_method_codec.h>

#include <QApplication>
#include <QHash>
#include <QSet>
#include <QTest>

#include <chrono>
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

    bool run(KDAB::Embedder::Features features)
    {
        m_embedder = std::make_unique<KDAB::Embedder>(features);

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

            const int64_t arg = call.arguments()->LongValue();
            if (call.method_name() == "ready")
                m_ready.insert(arg);
            else if (call.method_name() == "clicked")
                ++m_clicks[arg];
            else if (call.method_name() == "pointerDown")
                m_lastPointerDown = std::chrono::microseconds(arg);
            else if (call.method_name() == "buttons")
                m_buttons << int(arg);
            result->Success();
        });

        std::string arg0 = "button_app";
        char *argv[] = { arg0.data(), nullptr };
        return m_embedder->runFlutter(1, argv, BUTTON_APP_DIR, FLUTTER_ICUDTL);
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
    QList<int> m_buttons;
    QList<Key> m_keys;
};

template<typename Test>
int runFlutterTest(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication::setAttribute(Qt::AA_DontCheckOpenGLContextThreadAffinity);
    QSurfaceFormat::setDefaultFormat(KDAB::Embedder::surfaceFormat({}));

    QApplication app(argc, argv);
    Test test;
    return QTest::qExec(&test, argc, argv);
}
