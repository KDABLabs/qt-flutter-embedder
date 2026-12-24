/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#pragma once

#include <QMatrix4x4>
#include <QRectF>
#include <QString>
#include <QVariant>

#include <embedder.h>

class QInputMethodEvent;
class QJsonArray;
class QJsonObject;

namespace KDAB {
class Embedder;

/// Implements the flutter/textinput channel on top of QInputMethod.
/// There's one per engine, as Flutter only has one focused text field at a time.
class TextInput
{
public:
    explicit TextInput(Embedder &);

    /// Returns whether a text field of the given view has focus
    bool isActive(FlutterViewId) const;

    /// Returns whether the input method is being reset. What it sends meanwhile is already in Flutter's text.
    bool isResetting() const;

    QVariant query(FlutterViewId, Qt::InputMethodQuery) const;
    void handleInputMethodEvent(FlutterViewId, const QInputMethodEvent &);

    /// Handles a key press that the framework didn't. Returns whether it was used.
    bool handleKeyPress(FlutterViewId, int key, Qt::KeyboardModifiers, const QString &text);

    void updateInputMethod(Qt::InputMethodQueries);

private:
    /// The offsets are in UTF-16 units, both in Flutter and in Qt
    struct State
    {
        QString text;
        int selectionBase = 0;
        int selectionExtent = 0;
        int composingStart = -1;
        int composingEnd = -1;

        bool isComposing() const;
        int selectionStart() const;
        int selectionEnd() const;
        void replace(int start, int end, const QString &);
        State withoutPreedit() const;
        bool operator==(const State &) const = default;
    };

    bool handleMethod(const QString &method, const QJsonValue &args);
    void configure(const QJsonObject &);
    void setEditingState(const QJsonObject &);
    void setClient(int id);
    void resetInputMethod();
    void insertText(const QString &);
    void setState(const State &);
    void sendState(const State &old);
    void invokeMethod(const QString &method, const QJsonArray &args);

    Embedder &m_embedder;
    State m_state;
    int m_client = 0; // Flutter's start at 1
    FlutterViewId m_viewId = 0;
    QString m_inputType;
    QString m_inputAction;
    Qt::InputMethodHints m_hints;
    bool m_deltaModel = false;
    bool m_resetting = false;
    QRectF m_caretRect;
    QMatrix4x4 m_transform;
};
}
