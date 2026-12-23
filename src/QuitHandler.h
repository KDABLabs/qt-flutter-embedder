/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QList>
#include <QObject>

namespace KDAB {
class Embedder;

/// Asks the Flutter apps before QCoreApplication::quit() closes any window.
/// There's one for the whole process, as it can only quit once all embedders agree.
class QuitHandler : public QObject
{
    Q_OBJECT
public:
    static QuitHandler &instance();

    void addEmbedder(Embedder &);
    void removeEmbedder(Embedder &);

    /// Returns whether all apps agreed and Qt is now closing the windows
    bool isQuitting() const;

    bool eventFilter(QObject *watched, QEvent *) override;

private:
    using QObject::QObject;
    void askNext();
    void quit();

    QList<Embedder *> m_embedders;
    QList<Embedder *> m_pending; // Not asked yet
    Embedder *m_asking = nullptr;
    bool m_quitRequested = false;
    bool m_quitting = false;
};
}
