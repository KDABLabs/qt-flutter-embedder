/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QQueue>

#include <functional>

namespace KDAB {

/// Keeps the keyboard, input method and pointer events in order, as Flutter only takes one key at a time.
/// There's one per engine, as the state of the keyboard and the mouse is shared by all views.
class InputQueue
{
public:
    /// Sends the event now, unless there are others waiting
    void enqueue(std::function<void()> send);

    /// Makes the next events wait until resume() is called as many times
    void hold();
    void resume();

    void clear();

private:
    void sendPending();

    QQueue<std::function<void()>> m_pending;
    int m_holds = 0;
};
}
