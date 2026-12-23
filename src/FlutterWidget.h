/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QPointer>
#include <QWidget>

namespace KDAB {
class FlutterWindow;

/// Shows a Flutter view inside a QWidget UI.
/// Create the Embedder with Feature::Embedded, so its windows don't show up on their own first.
///
/// Embedder keeps ownership of the window. Destroying the widget removes the view from Flutter,
/// except for the main one, which Flutter can't remove. That one is hidden and can be put in another widget.
///
/// The widget and the embedder can be destroyed in any order.
class FlutterWidget : public QWidget
{
    Q_OBJECT
public:
    explicit FlutterWidget(FlutterWindow &, QWidget *parent = nullptr);
    ~FlutterWidget() override;

    /// Returns nullptr if the embedder was destroyed
    FlutterWindow *flutterWindow() const;

    QSize sizeHint() const override;

protected:
    bool eventFilter(QObject *, QEvent *) override;

private:
    QPointer<FlutterWindow> m_flutterWindow;
    QWidget *m_container = nullptr;
};
}
