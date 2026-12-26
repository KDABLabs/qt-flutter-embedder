/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QInputMethodEvent>

using namespace KDAB;
using namespace Qt::StringLiterals;
using Field = ButtonApp::Field;
using NativeKey = ButtonApp::NativeKey;
using Text = ButtonApp::Text;

namespace {
const NativeKey s_a = { Qt::Key_A, 0x26, 0x61, "a" };
const NativeKey s_b = { Qt::Key_B, 0x38, 0x62, "b" };
const NativeKey s_shiftA = { Qt::Key_A, 0x26, 0x41, "A" };
const NativeKey s_ctrlA = { Qt::Key_A, 0x26, 0x61, "\x01" };
const NativeKey s_ctrlB = { Qt::Key_B, 0x38, 0x62, "\x02" };
const NativeKey s_eacute = { Qt::Key_Eacute, 0x0b, 0xe9, u"\u00e9"_s };
const NativeKey s_space = { Qt::Key_Space, 0x41, 0x20, " " };
const NativeKey s_enter = { Qt::Key_Return, 0x24, 0xff0d, "\r" };
const NativeKey s_backspace = { Qt::Key_Backspace, 0x16, 0xff08, "\b" };
const NativeKey s_left = { Qt::Key_Left, 0x71, 0xff51, {} };
const NativeKey s_home = { Qt::Key_Home, 0x6e, 0xff50, {} };
const NativeKey s_control = { Qt::Key_Control, 0x25, 0xffe3, {} };
const QString s_ni = u"\u4f60"_s;
const QString s_emoji = u"\U0001F600"_s;
const QString s_emoji2 = u"\U0001F601"_s; // Same high surrogate
}

/// Text fields are cleared when focused
class TestTextInput : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Embedder::Feature::MultiWindow));
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
    }

    // INPUT-008
    void onlyEnabledInTextFields()
    {
        QVERIFY(!query(Qt::ImEnabled).toBool());
        focus(Field::Single);
        QVERIFY(query(Qt::ImEnabled).toBool());

        unfocus();
    }

    // INPUT-008
    void typing()
    {
        focus(Field::Single);
        for (const auto &key : { s_shiftA, s_a, s_space, s_eacute })
            type(key);
        QTRY_COMPARE(text(Field::Single), u"Aa \u00e9"_s);
        QCOMPARE(m_app.text(Field::Single), Text({ u"Aa \u00e9"_s, 4, 4, -1, -1 }));
    }

    // INPUT-008
    void editingKeys()
    {
        focus(Field::Single);
        for (const auto &key : { s_a, s_a, s_a, s_backspace, s_left, s_b, s_home, s_b })
            type(key);
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "baba", 1, 1, -1, -1 }));
    }

    // INPUT-008
    void shortcutsDontInsertText()
    {
        focus(Field::Single);
        type(s_a);
        ButtonApp::sendKey(window(), QEvent::KeyPress, s_control);
        type(s_ctrlB, Qt::ControlModifier);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, s_control, Qt::ControlModifier);
        type(s_b);
        QTRY_COMPARE(text(Field::Single), "ab");
    }

    // INPUT-008
    void enter()
    {
        focus(Field::Multiline);
        for (const auto &key : { s_a, s_enter, s_b })
            type(key);
        QTRY_COMPARE(text(Field::Multiline), "a\nb");
        QVERIFY(m_app.submitted().isEmpty());

        focus(Field::Single);
        type(s_a);
        type(s_enter);
        QTRY_COMPARE(m_app.submitted(), QStringList("a"));
        QCOMPARE(text(Field::Single), "a");
    }

    // INPUT-001
    // INPUT-008
    void clickingAnotherFieldWhileTyping()
    {
        focus(Field::Single);
        for (const auto &key : { s_a, s_b, s_a, s_b })
            type(key);
        ButtonApp::click(window(), ButtonApp::fieldCenter(window(), Field::Multiline));
        QTRY_COMPARE(text(Field::Single), "abab");
        QTRY_COMPARE(query(Qt::ImSurroundingText).toString(), text(Field::Multiline));
    }

    // INPUT-008
    void preeditAndCommit()
    {
        focus(Field::Single);
        type(s_a);
        type(s_b);
        type(s_left);
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "ab", 1, 1, -1, -1 }));

        inputMethodEvent("n");
        inputMethodEvent("ni", {}, { { QInputMethodEvent::Cursor, 1, 1 } });
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "anib", 2, 2, 1, 3 }));

        // Qt doesn't want the preedit in here
        QCOMPARE(query(Qt::ImSurroundingText).toString(), "ab");
        QCOMPARE(query(Qt::ImCursorPosition).toInt(), 1);

        inputMethodEvent({}, s_ni);
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "a" + s_ni + "b", 2, 2, -1, -1 }));
    }

    // INPUT-008
    void keysAndInputMethodKeepTheirOrder()
    {
        focus(Field::Single);
        type(s_a);
        inputMethodEvent({}, s_ni);
        type(s_b);
        QTRY_COMPARE(text(Field::Single), "a" + s_ni + "b");
    }

    // INPUT-008
    void changingFieldKeepsPreedit()
    {
        focus(Field::Single);
        inputMethodEvent("ni");
        QTRY_COMPARE(text(Field::Single), "ni");

        focus(Field::Multiline);
        type(s_a);
        QTRY_COMPARE(text(Field::Multiline), "a");
        QCOMPARE(text(Field::Single), "ni");
    }

    // INPUT-008
    void cancelledPreedit()
    {
        focus(Field::Single);
        type(s_a);
        QTRY_COMPARE(text(Field::Single), "a");
        inputMethodEvent("ni");
        QTRY_COMPARE(text(Field::Single), "ani");
        inputMethodEvent({});
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "a", 1, 1, -1, -1 }));
    }

    // INPUT-008
    void replacement()
    {
        focus(Field::Single);
        inputMethodEvent({}, "helo wrld");
        QInputMethodEvent ev;
        ev.setCommitString("world", -4, 4);
        QCoreApplication::sendEvent(&window(), &ev);
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "helo world", 10, 10, -1, -1 }));
    }

    // INPUT-008
    void emoji()
    {
        focus(Field::Single);
        inputMethodEvent({}, "a" + s_emoji);
        QTRY_COMPARE(m_app.text(Field::Single), Text({ "a" + s_emoji, 3, 3, -1, -1 }));
        type(s_backspace);
        QTRY_COMPARE(text(Field::Single), "a");
    }

    // INPUT-008
    void queries()
    {
        focus(Field::Single);
        QCOMPARE(query(Qt::ImHints).toInt() & Qt::ImhHiddenText, 0);
        for (int i = 0; i < 10; ++i)
            type(s_a);

        const QRect field(window().width() / 2 - 150, 0, 300, 36);
        QTRY_VERIFY(query(Qt::ImCursorRectangle).toRectF().left() > field.left() + 20);
        QVERIFY(field.contains(query(Qt::ImCursorRectangle).toRectF().toAlignedRect()));

        selectAll();
        QTRY_COMPARE(query(Qt::ImCurrentSelection).toString(), "aaaaaaaaaa");

        focus(Field::Multiline);
        QVERIFY(query(Qt::ImHints).toInt() & Qt::ImhMultiLine);
        QTRY_VERIFY(query(Qt::ImCursorRectangle).toRectF().top() >= 36);

        focus(Field::Password);
        QVERIFY(query(Qt::ImHints).toInt() & Qt::ImhHiddenText);
        QVERIFY(query(Qt::ImHints).toInt() & Qt::ImhSensitiveData);
    }

    // INPUT-008
    void deltas()
    {
        ButtonApp::click(window(), ButtonApp::fieldCenter(window(), Field::Delta));
        QTRY_VERIFY(query(Qt::ImSurroundingText).toString().isEmpty() && query(Qt::ImEnabled).toBool()
                    && !(query(Qt::ImHints).toInt() & Qt::ImhHiddenText));

        type(s_a);
        type(s_b);
        QTRY_COMPARE(m_app.text(Field::Delta), Text({ "ab", 2, 2, -1, -1 }));

        inputMethodEvent({}, s_emoji);
        QTRY_COMPARE(text(Field::Delta), "ab" + s_emoji);

        QInputMethodEvent replace;
        replace.setCommitString(s_emoji2, -2, 2);
        QCoreApplication::sendEvent(&window(), &replace);
        QTRY_COMPARE(text(Field::Delta), "ab" + s_emoji2);

        QInputMethodEvent remove;
        remove.setCommitString({}, -3, 3);
        QCoreApplication::sendEvent(&window(), &remove);
        QTRY_COMPARE(m_app.text(Field::Delta), Text({ "a", 1, 1, -1, -1 }));

        inputMethodEvent({}, {}, { { QInputMethodEvent::Selection, 0, 1 } });
        QTRY_COMPARE(m_app.text(Field::Delta), Text({ "a", 0, 1, -1, -1 }));

        QCOMPARE(m_app.deltas(), QStringList({ "TextEditingDeltaInsertion", "TextEditingDeltaInsertion", "TextEditingDeltaInsertion", "TextEditingDeltaReplacement", "TextEditingDeltaDeletion", "TextEditingDeltaNonTextUpdate" }));
    }

    // INPUT-008
    void secondaryWindow()
    {
        focus(Field::Single);

        FlutterWindow *secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        const FlutterViewId id = secondary->id();
        QTRY_VERIFY_WITH_TIMEOUT(secondary->isVisible() && m_app.isReady(id), 10000);

        ButtonApp::click(*secondary, ButtonApp::fieldCenter(*secondary, Field::Single));
        QTRY_VERIFY(query(*secondary, Qt::ImEnabled).toBool());
        QVERIFY(!query(Qt::ImEnabled).toBool());

        ButtonApp::sendKey(*secondary, QEvent::KeyPress, s_b);
        ButtonApp::sendKey(*secondary, QEvent::KeyRelease, s_b);
        QTRY_COMPARE(m_app.text(Field::Single, id).text, "b");
        QCOMPARE(text(Field::Single), "");
    }

    void cleanupTestCase()
    {
        if (!m_app.embedder().engine())
            return;
        const auto windows = QGuiApplication::topLevelWindows();
        for (QWindow *w : windows)
            w->close();
    }

private:
    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    void type(const NativeKey &key, Qt::KeyboardModifiers modifiers = {})
    {
        ButtonApp::sendKey(window(), QEvent::KeyPress, key, modifiers);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, key, modifiers);
    }

    void selectAll()
    {
        ButtonApp::sendKey(window(), QEvent::KeyPress, s_control);
        type(s_ctrlA, Qt::ControlModifier);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, s_control, Qt::ControlModifier);
    }

    void unfocus()
    {
        m_app.waitForFrame(); // Fields ignore clicks outside until they are rebuilt with the focus
        ButtonApp::click(window(), QPoint(10, 10));
        QTRY_VERIFY(!query(Qt::ImEnabled).toBool());
    }

    void focus(Field field)
    {
        unfocus(); // So we know when the new field got focus
        ButtonApp::click(window(), ButtonApp::fieldCenter(window(), field));
        QTRY_VERIFY(query(Qt::ImEnabled).toBool());
        m_app.resetKeys();
        selectAll();
        type(s_backspace);
        QTRY_COMPARE(m_app.keys().size(), 6);
        QTRY_COMPARE(text(field), "");
        QTRY_COMPARE(query(Qt::ImSurroundingText).toString(), "");
    }

    QString text(Field field) const
    {
        return m_app.text(field).text;
    }

    void inputMethodEvent(const QString &preedit, const QString &commit = {},
                          const QList<QInputMethodEvent::Attribute> &attributes = {})
    {
        QInputMethodEvent ev(preedit, attributes);
        ev.setCommitString(commit);
        QCoreApplication::sendEvent(&window(), &ev);
    }

    QVariant query(Qt::InputMethodQuery query) const
    {
        return this->query(window(), query);
    }

    static QVariant query(QWindow &window, Qt::InputMethodQuery query)
    {
        QInputMethodQueryEvent ev(query);
        QCoreApplication::sendEvent(&window, &ev);
        return ev.value(query);
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestTextInput>(argc, argv);
}

#include "tst_textinput.moc"
