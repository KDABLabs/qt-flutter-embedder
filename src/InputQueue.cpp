/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "InputQueue.h"

#include <utility>

using namespace KDAB;

void InputQueue::enqueue(std::function<void()> send)
{
    m_pending.enqueue(std::move(send));
    sendPending();
}

void InputQueue::hold()
{
    m_held = true;
}

void InputQueue::resume()
{
    m_held = false;
    sendPending();
}

void InputQueue::clear()
{
    m_pending.clear();
    m_held = false;
}

void InputQueue::sendPending()
{
    while (!m_held && !m_pending.isEmpty()) {
        const auto send = m_pending.dequeue();
        send();
    }
}
