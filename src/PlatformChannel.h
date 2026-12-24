/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QString>

#include <functional>

class QJsonObject;
class QJsonValue;

namespace KDAB {
class Embedder;

/// Implements the flutter/platform channel: clipboard, application title, system sounds and exit
class PlatformChannel
{
public:
    explicit PlatformChannel(Embedder &);

    /// Asks the app if it's fine to exit. The callback gets "exit", "cancel" or empty if nothing replied.
    /// Returns false if the app isn't running or ready to be asked, in which case the callback isn't called.
    bool requestExit(std::function<void(const QString &response)>);

private:
    using Reply = std::function<void(const QByteArray &)>;
    void handleMethod(const QString &method, const QJsonValue &args, const Reply &);
    void exitApplication(const QJsonObject &args, const Reply &);

    Embedder &m_embedder;
    bool m_appInitialized = false;
};
}
