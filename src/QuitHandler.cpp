/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "QuitHandler.h"
#include "Embedder.h"

#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
#include <QScopedValueRollback>
#include <QWindow>

#include <algorithm>
#include <utility>

using namespace KDAB;

QuitHandler &QuitHandler::instance()
{
    static QPointer<QuitHandler> s_instance;
    if (!s_instance) {
        s_instance = new QuitHandler(qApp);
        qApp->installEventFilter(s_instance);
    }
    return *s_instance;
}

void QuitHandler::addEmbedder(Embedder &embedder)
{
    m_embedders << &embedder;
}

void QuitHandler::removeEmbedder(Embedder &embedder)
{
    m_embedders.removeOne(&embedder);
    m_pending.removeOne(&embedder);
    if (m_asking == &embedder) {
        m_asking = nullptr;
        QMetaObject::invokeMethod(this, &QuitHandler::askNext, Qt::QueuedConnection);
    }
}

bool QuitHandler::isQuitting() const
{
    return m_quitting;
}

bool QuitHandler::eventFilter(QObject *watched, QEvent *ev)
{
    if (ev->type() != QEvent::Quit || watched != qApp || m_quitting)
        return false;

    if (std::none_of(m_embedders.cbegin(), m_embedders.cend(), [](auto e) { return e->engine(); }))
        return false;

    ev->ignore();
    if (!std::exchange(m_quitRequested, true)) {
        // Without windows the user couldn't see why it was vetoed, nor try again
        const auto windows = QGuiApplication::topLevelWindows();
        if (std::any_of(windows.cbegin(), windows.cend(), [](auto w) { return w->isVisible(); }))
            m_pending = m_embedders;
        askNext();
    }
    return true;
}

void QuitHandler::askNext()
{
    while (!m_pending.isEmpty()) {
        Embedder *embedder = m_pending.takeFirst();
        const bool asked = embedder->confirmExit([this](bool allowed) {
            m_asking = nullptr;
            if (allowed) {
                askNext();
            } else {
                m_pending.clear();
                m_quitRequested = false;
            }
        });
        if (asked) {
            m_asking = embedder;
            return;
        }
    }

    // Queued, as we can still be inside the original quit(), or in an engine task
    QMetaObject::invokeMethod(this, &QuitHandler::quit, Qt::QueuedConnection);
}

void QuitHandler::quit()
{
    m_quitRequested = false;
    const QScopedValueRollback quitting(m_quitting, true);
    QCoreApplication::quit();
}
