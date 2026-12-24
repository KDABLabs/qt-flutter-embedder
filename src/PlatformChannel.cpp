/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "PlatformChannel.h"
#include "Embedder.h"
#include "FlutterWindow.h"

#include "binary_messenger_impl.h"

#include <QApplication>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>

using namespace KDAB;

static const char s_channel[] = "flutter/platform";

static QByteArray success(const QJsonValue &result = {})
{
    return QJsonDocument(QJsonArray { result }).toJson(QJsonDocument::Compact);
}

static QByteArray error(const QString &code, const QString &message)
{
    return QJsonDocument(QJsonArray { code, message, QJsonValue() }).toJson(QJsonDocument::Compact);
}

PlatformChannel::PlatformChannel(Embedder &embedder)
    : m_embedder(embedder)
{
    embedder.binaryMessenger()->SetMessageHandler(
        s_channel, [this](const uint8_t *data, size_t size, const flutter::BinaryReply &reply) {
            const auto json = QByteArray::fromRawData(reinterpret_cast<const char *>(data), qsizetype(size));
            const QJsonObject call = QJsonDocument::fromJson(json).object();
            handleMethod(call["method"].toString(), call["args"], [reply](const QByteArray &response) {
                reply(reinterpret_cast<const uint8_t *>(response.constData()), size_t(response.size()));
            });
        });
}

void PlatformChannel::handleMethod(const QString &method, const QJsonValue &args, const Reply &reply)
{
    if (method == "Clipboard.setData") {
        QGuiApplication::clipboard()->setText(args["text"].toString());
        reply(success());
    } else if (method == "Clipboard.getData") {
        if (args.toString() != "text/plain") {
            reply(error("Unknown Clipboard Format", "Only text is supported"));
            return;
        }
        const QMimeData *data = QGuiApplication::clipboard()->mimeData();
        if (data && data->hasText())
            reply(success(QJsonObject { { "text", data->text() } }));
        else
            reply(success());
    } else if (method == "Clipboard.hasStrings") {
        const QMimeData *data = QGuiApplication::clipboard()->mimeData();
        reply(success(QJsonObject { { "value", data && data->hasText() } }));
    } else if (method == "SystemChrome.setApplicationSwitcherDescription") {
        // MaterialApp sends an empty one if the app doesn't set it
        const QString title = args["label"].toString();
        if (!title.isEmpty())
            m_embedder.mainWindow().setTitle(title);
        reply(success());
    } else if (method == "System.initializationComplete") {
        m_appInitialized = true;
        reply(success());
    } else if (method == "System.exitApplication") {
        exitApplication(args.toObject(), reply);
    } else if (method == "SystemSound.play") {
        // The others are for touch screens, Flutter's desktop embedders ignore them too
        if (args == "SystemSoundType.alert")
            QApplication::beep();
        reply(success());
    } else if (method == "SystemNavigator.pop") {
        reply(success());
        QCoreApplication::exit();
    } else {
        reply({});
    }
}

void PlatformChannel::exitApplication(const QJsonObject &args, const Reply &reply)
{
    const auto respond = [reply, exitCode = args["exitCode"].toInt()](bool exit) {
        reply(success(QJsonObject { { "response", exit ? "exit" : "cancel" } }));
        // Not quit(), it closes the windows first, which would ask the app again
        if (exit)
            QCoreApplication::exit(exitCode);
    };

    const bool asked = args["type"] != "required" && requestExit([respond](const QString &response) {
        respond(response == "exit");
    });

    if (!asked)
        respond(true);
}

bool PlatformChannel::requestExit(std::function<void(const QString &)> callback)
{
    if (!m_appInitialized || !m_embedder.engine())
        return false;

    const QByteArray json = R"({"method":"System.requestAppExit","args":[{"type":"cancelable"}]})";
    m_embedder.binaryMessenger()->Send(
        s_channel, reinterpret_cast<const uint8_t *>(json.constData()), size_t(json.size()),
        [callback = std::move(callback)](const uint8_t *data, size_t size) {
            const auto reply = QByteArray::fromRawData(reinterpret_cast<const char *>(data), qsizetype(size));
            callback(QJsonDocument::fromJson(reply)[0]["response"].toString());
        });
    return true;
}
