/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "TextInput.h"
#include "Embedder.h"
#include "FlutterWindow.h"
#include "PlatformViews.h"

#include "binary_messenger_impl.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

using namespace KDAB;

static const char s_channel[] = "flutter/textinput";

static QRectF toRect(const QJsonObject &obj)
{
    return { obj["x"].toDouble(), obj["y"].toDouble(), obj["width"].toDouble(), obj["height"].toDouble() };
}

bool TextInput::State::isComposing() const
{
    return composingStart != composingEnd;
}

int TextInput::State::selectionStart() const
{
    return std::min(selectionBase, selectionExtent);
}

int TextInput::State::selectionEnd() const
{
    return std::max(selectionBase, selectionExtent);
}

/// Replaces the range and leaves the cursor after the new text
void TextInput::State::replace(int start, int end, const QString &newText)
{
    text.replace(start, end - start, newText);
    selectionBase = selectionExtent = start + int(newText.size());
}

/// Flutter has the preedit in the text, while Qt has it separately
TextInput::State TextInput::State::withoutPreedit() const
{
    State result = *this;
    if (isComposing())
        result.replace(composingStart, composingEnd, {});
    result.composingStart = result.composingEnd = -1;
    return result;
}

TextInput::TextInput(Embedder &embedder)
    : m_embedder(embedder)
{
    embedder.binaryMessenger()->SetMessageHandler(
        s_channel, [this](const uint8_t *data, size_t size, const flutter::BinaryReply &reply) {
            const auto json = QByteArray::fromRawData(reinterpret_cast<const char *>(data), qsizetype(size));
            const QJsonObject call = QJsonDocument::fromJson(json).object();
            if (handleMethod(call["method"].toString(), call["args"])) {
                const QByteArray success = "[null]";
                reply(reinterpret_cast<const uint8_t *>(success.constData()), size_t(success.size()));
            } else {
                reply(nullptr, 0);
            }
        });
}

bool TextInput::isActive(FlutterViewId viewId) const
{
    return m_client && m_viewId == viewId;
}

bool TextInput::isResetting() const
{
    return m_resetting;
}

bool TextInput::handleMethod(const QString &method, const QJsonValue &args)
{
    if (method == "TextInput.setClient") {
        m_embedder.m_platformViews->setFocusedView(-1); // It wasn't cleared if there was a hot restart
        setClient(args[0].toInt());
        configure(args[1].toObject());
    } else if (method == "TextInput.updateConfig") {
        configure(args.toObject());
    } else if (method == "TextInput.clearClient") {
        setClient(0);
    } else if (method == "TextInput.setPlatformViewClient") {
        setClient(0);
        m_embedder.m_platformViews->setFocusedView(args["platformViewId"].toInteger(-1));
    } else if (method == "TextInput.setEditingState") {
        setEditingState(args.toObject());
    } else if (method == "TextInput.show") {
        if (m_inputType != "TextInputType.none")
            QGuiApplication::inputMethod()->show();
    } else if (method == "TextInput.hide") {
        QGuiApplication::inputMethod()->hide();
    } else if (method == "TextInput.setCaretRect") {
        m_caretRect = toRect(args.toObject());
        updateInputMethod(Qt::ImCursorRectangle);
    } else if (method == "TextInput.setEditableSizeAndTransform") {
        const QJsonArray transform = args["transform"].toArray();
        if (transform.size() == 16) {
            // Flutter's is column-major
            for (int i = 0; i < 16; ++i)
                m_transform(i % 4, i / 4) = float(transform[i].toDouble());
            updateInputMethod(Qt::ImCursorRectangle);
        }
    } else {
        return false;
    }

    return true;
}

void TextInput::setClient(int id)
{
    const State old = std::exchange(m_state, {});
    m_client = id;
    if (old.isComposing())
        resetInputMethod();
    updateInputMethod(Qt::ImQueryAll);
}

void TextInput::configure(const QJsonObject &config)
{
    const QJsonObject inputType = config["inputType"].toObject();
    m_inputType = inputType["name"].toString();
    m_inputAction = config["inputAction"].toString();
    m_deltaModel = config["enableDeltaModel"].toBool();
    m_viewId = config["viewId"].toInteger();

    m_hints = {};
    if (config["obscureText"].toBool())
        m_hints |= Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText;
    if (!config["autocorrect"].toBool(true))
        m_hints |= Qt::ImhNoPredictiveText;

    if (m_inputType == "TextInputType.multiline")
        m_hints |= Qt::ImhMultiLine;
    else if (m_inputType == "TextInputType.number")
        m_hints |= inputType["signed"].toBool() || inputType["decimal"].toBool() ? Qt::ImhFormattedNumbersOnly : Qt::ImhDigitsOnly;
    else if (m_inputType == "TextInputType.phone")
        m_hints |= Qt::ImhDialableCharactersOnly;
    else if (m_inputType == "TextInputType.emailAddress")
        m_hints |= Qt::ImhEmailCharactersOnly;
    else if (m_inputType == "TextInputType.url")
        m_hints |= Qt::ImhUrlCharactersOnly;

    updateInputMethod(Qt::ImQueryAll);
}

void TextInput::setEditingState(const QJsonObject &json)
{
    const State old = m_state;

    m_state.text = json["text"].toString();
    const auto offset = [&](const char *key, int min) {
        return std::clamp(json[QLatin1String(key)].toInt(-1), min, int(m_state.text.size()));
    };

    // -1 if there's no selection
    m_state.selectionBase = offset("selectionBase", 0);
    m_state.selectionExtent = offset("selectionExtent", 0);
    m_state.composingStart = offset("composingBase", -1);
    m_state.composingEnd = offset("composingExtent", -1);

    if (old.isComposing() && !m_state.isComposing())
        resetInputMethod();
    updateInputMethod(Qt::ImQueryInput);
}

/// Makes the input method forget its preedit
void TextInput::resetInputMethod()
{
    if (!m_embedder.isFocused())
        return;

    m_resetting = true;
    QGuiApplication::inputMethod()->reset();
    m_resetting = false;
}

void TextInput::updateInputMethod(Qt::InputMethodQueries queries)
{
    if (m_embedder.isFocused())
        QGuiApplication::inputMethod()->update(queries);
}

QVariant TextInput::query(FlutterViewId viewId, Qt::InputMethodQuery query) const
{
    const bool enabled = isActive(viewId) && m_inputType != "TextInputType.none";
    if (query == Qt::ImEnabled)
        return enabled;
    if (!enabled)
        return {};

    const State state = m_state.withoutPreedit();
    switch (query) {
    case Qt::ImHints:
        return int(m_hints);
    case Qt::ImCursorRectangle:
        return m_transform.mapRect(m_caretRect);
    case Qt::ImSurroundingText:
        return state.text;
    case Qt::ImCursorPosition:
    case Qt::ImAbsolutePosition:
        return state.selectionExtent;
    case Qt::ImAnchorPosition:
        return state.selectionBase;
    case Qt::ImCurrentSelection:
        return state.text.mid(state.selectionStart(), state.selectionEnd() - state.selectionStart());
    case Qt::ImTextBeforeCursor:
        return state.text.left(state.selectionExtent);
    case Qt::ImTextAfterCursor:
        return state.text.mid(state.selectionExtent);
    default:
        return {};
    }
}

void TextInput::handleInputMethodEvent(FlutterViewId viewId, const QInputMethodEvent &ev)
{
    if (!isActive(viewId))
        return;

    State state = m_state.withoutPreedit();
    const QString preedit = ev.preeditString();

    if (!ev.commitString().isEmpty() || ev.replacementLength() > 0) {
        // The replacement is relative to the cursor, without the selection
        const int cursor = state.selectionStart();
        state.replace(cursor, state.selectionEnd(), {});
        const int size = int(state.text.size());
        const int start = std::clamp(cursor + ev.replacementStart(), 0, size);
        state.replace(start, std::clamp(start + ev.replacementLength(), start, size), ev.commitString());
    } else if (!preedit.isEmpty()) {
        state.replace(state.selectionStart(), state.selectionEnd(), {});
    }

    const int preeditStart = state.selectionStart();
    if (!preedit.isEmpty()) {
        state.replace(preeditStart, preeditStart, preedit);
        state.composingStart = preeditStart;
        state.composingEnd = preeditStart + int(preedit.size());
    }

    for (const auto &attribute : ev.attributes()) {
        if (attribute.type == QInputMethodEvent::Cursor && !preedit.isEmpty()) {
            state.selectionBase = state.selectionExtent = preeditStart + std::clamp(attribute.start, 0, int(preedit.size()));
        } else if (attribute.type == QInputMethodEvent::Selection && preedit.isEmpty()) {
            const int size = int(state.text.size());
            state.selectionBase = std::clamp(attribute.start, 0, size);
            state.selectionExtent = std::clamp(attribute.start + attribute.length, 0, size);
        }
    }

    setState(state);
}

bool TextInput::handleKeyPress(FlutterViewId viewId, int key, Qt::KeyboardModifiers modifiers, const QString &text)
{
    if (!isActive(viewId))
        return false;

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (m_inputType == "TextInputType.multiline" && m_inputAction == "TextInputAction.newline")
            insertText("\n");
        invokeMethod("TextInputClient.performAction", { m_client, m_inputAction });
        return true;
    }

    // AltGr is not one of these
    if (modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;

    const auto ucs4 = text.toUcs4();
    if (ucs4.isEmpty() || !QChar::isPrint(ucs4.first()))
        return false;

    insertText(text);
    return true;
}

void TextInput::insertText(const QString &text)
{
    State state = m_state.withoutPreedit();
    state.replace(state.selectionStart(), state.selectionEnd(), text);
    setState(state);
}

/// Sets a state that didn't come from Flutter
void TextInput::setState(const State &state)
{
    if (state == m_state)
        return;

    const State old = std::exchange(m_state, state);
    sendState(old);
    updateInputMethod(Qt::ImQueryInput);
}

void TextInput::sendState(const State &old)
{
    QJsonObject json = {
        { "selectionBase", m_state.selectionBase },
        { "selectionExtent", m_state.selectionExtent },
        { "selectionAffinity", "TextAffinity.downstream" },
        { "selectionIsDirectional", false },
        { "composingBase", m_state.composingStart },
        { "composingExtent", m_state.composingEnd },
    };

    if (!m_deltaModel) {
        json["text"] = m_state.text;
        invokeMethod("TextInputClient.updateEditingState", { m_client, json });
        return;
    }

    const QString &from = old.text;
    const QString &to = m_state.text;
    int start = -1;
    int end = -1;
    QString deltaText;
    if (from != to) {
        const int minSize = int(std::min(from.size(), to.size()));
        start = int(std::mismatch(from.cbegin(), from.cbegin() + minSize, to.cbegin()).first - from.cbegin());
        int suffix = int(std::mismatch(from.crbegin(), from.crbegin() + (minSize - start), to.crbegin()).first - from.crbegin());

        // JSON can't have half a surrogate pair
        if (start > 0 && from[start - 1].isHighSurrogate())
            --start;
        if (suffix > 0 && from[from.size() - suffix].isLowSurrogate())
            --suffix;

        end = int(from.size()) - suffix;
        deltaText = to.mid(start, to.size() - suffix - start);
    }

    json["oldText"] = from;
    json["deltaText"] = deltaText;
    json["deltaStart"] = start;
    json["deltaEnd"] = end;
    const QJsonObject deltas = { { "deltas", QJsonArray { json } } };
    invokeMethod("TextInputClient.updateEditingStateWithDeltas", { m_client, deltas });
}

void TextInput::invokeMethod(const QString &method, const QJsonArray &args)
{
    if (!m_embedder.engine())
        return;

    const QByteArray json = QJsonDocument(QJsonObject { { "method", method }, { "args", args } }).toJson(QJsonDocument::Compact);
    m_embedder.binaryMessenger()->Send(s_channel, reinterpret_cast<const uint8_t *>(json.constData()), size_t(json.size()));
}
