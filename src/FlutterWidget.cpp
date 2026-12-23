/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "FlutterWidget.h"
#include "FlutterWindow.h"

#include <QFocusEvent>
#include <QVBoxLayout>

#include <utility>

using namespace KDAB;

FlutterWidget::FlutterWidget(FlutterWindow &window, QWidget *parent)
    : QWidget(parent)
    , m_flutterWindow(&window)
    , m_container(QWidget::createWindowContainer(&window, this))
{
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_container);

    m_container->setFocusPolicy(Qt::StrongFocus);
    m_container->installEventFilter(this);
    setFocusProxy(m_container);

    connect(&window, &FlutterWindow::focusLeft, this, [this](bool forward) {
        focusNextPrevChild(forward);
    });

    connect(&window, &FlutterWindow::focusRequested, this, [this] {
        const QWidget *focused = QWidget::window()->focusWidget();
        if (!focused || focused == m_container)
            m_container->setFocus();
        else
            m_flutterWindow->sendViewFocus(kUnfocused); // Otherwise the app shows a cursor
    });

    // QWindowContainer crashes if it outlives its window and is then reparented or loses its top-level
    connect(&window, &QObject::destroyed, this, [this] {
        delete std::exchange(m_container, nullptr);
    });
}

FlutterWidget::~FlutterWidget()
{
    if (m_flutterWindow) {
        m_flutterWindow->disconnect(this);
        m_flutterWindow->release();
    }

    delete m_container;
}

FlutterWindow *FlutterWidget::flutterWindow() const
{
    return m_flutterWindow;
}

QSize FlutterWidget::sizeHint() const
{
    return { 640, 480 };
}

bool FlutterWidget::eventFilter(QObject *watched, QEvent *ev)
{
    // The window only gets ActiveWindowFocusReason
    if (watched == m_container && ev->type() == QEvent::FocusIn && m_flutterWindow)
        m_flutterWindow->setNextFocusReason(static_cast<QFocusEvent *>(ev)->reason());

    return QWidget::eventFilter(watched, ev);
}
