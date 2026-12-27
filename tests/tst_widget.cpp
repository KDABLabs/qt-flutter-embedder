/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"
#include "FlutterWidget.h"

#include <QLineEdit>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QSignalSpy>
#include <QVBoxLayout>

using namespace KDAB;
using Feature = Embedder::Feature;
using Field = ButtonApp::Field;

/// A Flutter view between two line edits
struct Host : public QWidget
{
    explicit Host(FlutterWindow &window)
        : before(new QLineEdit(this))
        , flutter(new FlutterWidget(window, this))
        , after(new QLineEdit(this))
    {
        auto layout = new QVBoxLayout(this);
        layout->addWidget(before);
        layout->addWidget(flutter, 1);
        layout->addWidget(after);
        resize(600, 700);
    }

    bool showAndActivate()
    {
        before->setFocus();
        show();
        activateWindow();
        // qWaitForWindowActive() isn't enough, the view can still have the focus from the previous test
        return QTest::qWaitFor([this] { return QGuiApplication::focusWindow() == windowHandle(); });
    }

    QLineEdit *const before;
    FlutterWidget *flutter;
    QLineEdit *const after;
};

/// Records the keys that Flutter didn't use
struct KeyHost : public Host
{
    using Host::Host;

    void keyPressEvent(QKeyEvent *ev) override
    {
        keys << "press " + QKeySequence(ev->key()).toString();
        if (onKey)
            onKey();
    }

    void keyReleaseEvent(QKeyEvent *ev) override
    {
        keys << "release " + QKeySequence(ev->key()).toString();
    }

    QStringList keys;
    std::function<void()> onKey;
};

/// The tests share one engine, except for the ones about destruction
class TestWidget : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_app.run(Embedder::Features(Feature::MultiWindow) | Feature::Embedded));
        QVERIFY(!window().isVisible());
    }

    void init()
    {
        m_app.resetClicks();
        m_app.resetKeys();
    }

    // API-005
    void rendersInsideTheWidget()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);

        QVERIFY(!window().isTopLevel());
        QCOMPARE(window().size(), host.flutter->size());
        QCOMPARE(window().mapToGlobal(QPoint()), host.flutter->mapToGlobal(QPoint()));
        QTRY_COMPARE(imageColor(host), QColor(Qt::red));

        // The button is centered, so it only gets the click if Flutter knows the new size
        host.resize(800, 500);
        QTRY_COMPARE(window().size(), host.flutter->size());
        QTRY_COMPARE(imageColor(host), QColor(Qt::red));
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);
    }

    // API-005
    void movesToAnotherWidget()
    {
        for (int i = 0; i < 3; ++i) {
            Host host(window());
            QVERIFY(host.showAndActivate());
            verifyWorks(host);
        }
        QVERIFY(!window().isVisible());
        QVERIFY(window().isTopLevel());
        QVERIFY(m_app.embedder().engine());
    }

    // API-005
    void reparentedToAnotherTopLevel()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        // Like undocking
        host.flutter->setParent(nullptr);
        host.flutter->show();
        QVERIFY(QTest::qWaitForWindowExposed(host.flutter));
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 2);

        delete host.flutter;
        QVERIFY(!window().isVisible());
    }

    // API-005
    void closeAndReopenTopLevel()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        QVERIFY(host.close());
        QVERIFY(!window().isVisible());
        QTRY_COMPARE(m_app.lifecycle().last(), "hidden");
        QVERIFY(m_app.embedder().engine());

        m_app.resetClicks();
        QVERIFY(host.showAndActivate());
        verifyWorks(host);
    }

    // API-005
    // DESK-001
    void hostRefusesToQuit()
    {
        struct StubbornHost : public Host
        {
            using Host::Host;
            void closeEvent(QCloseEvent *ev) override
            {
                ev->setAccepted(canClose);
            }
            bool canClose = false;
        };

        StubbornHost host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);
        const int oldRequests = m_app.exitRequests();

        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        QCOMPARE(execApp(), s_stillRunning);
        QCOMPARE(m_app.exitRequests(), oldRequests + 1);
        verifyWorks(host);

        host.canClose = true;
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app.exitRequests(), oldRequests + 2);
    }

    // API-005
    // DESK-001
    void closingTheHostQuits()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);
        const int oldRequests = m_app.exitRequests();

        // There's no window left for the app to show why it vetoed
        m_app.setAllowExit(false);
        QTimer::singleShot(0, &host, &QWidget::close);
        QCOMPARE(execApp(), 0);
        QCOMPARE(m_app.exitRequests(), oldRequests);
        m_app.setAllowExit(true);
    }

    // API-005
    void tabMovesFocusInAndOut()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);
        host.before->setFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), host.windowHandle());

        m_app.resetViewFocus();
        sendTab(Qt::Key_Tab);
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        QTRY_VERIFY(m_app.viewFocus().contains("0 focused forward"));
        // Flutter focuses the route first
        sendTab(Qt::Key_Tab);
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));

        QVERIFY(tabUntilFocused(host, *host.after, Qt::Key_Tab));

        m_app.resetViewFocus();
        sendTab(Qt::Key_Backtab);
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        QTRY_VERIFY(m_app.viewFocus().contains("0 focused backward"));

        QVERIFY(tabUntilFocused(host, *host.before, Qt::Key_Backtab));
    }

    // API-005
    void typingGoesToTheFocusedSide()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        QVERIFY(ButtonApp::focusField(window(), Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        QTRY_VERIFY(!host.before->hasFocus());
        ButtonApp::sendKey(*QGuiApplication::focusWindow(), QEvent::KeyPress, s_keyA);
        ButtonApp::sendKey(*QGuiApplication::focusWindow(), QEvent::KeyRelease, s_keyA);
        QTRY_COMPARE(m_app.text(Field::Single).text, "a");
        QCOMPARE(host.before->text(), QString());

        QTest::mouseClick(host.before, Qt::LeftButton);
        QTRY_COMPARE(QGuiApplication::focusWindow(), host.windowHandle());
        QTRY_VERIFY(!ButtonApp::hasTextFocus(window()));
        ButtonApp::sendKey(*QGuiApplication::focusWindow(), QEvent::KeyPress, s_keyA);
        ButtonApp::sendKey(*QGuiApplication::focusWindow(), QEvent::KeyRelease, s_keyA);
        QTRY_COMPARE(host.before->text(), "a");
        QCOMPARE(m_app.text(Field::Single).text, "a");
    }

    // API-005
    void shortcuts()
    {
        Host host(window());
        QShortcut selectAll(QKeySequence(Qt::CTRL | Qt::Key_A), &host);
        QShortcut save(QKeySequence(Qt::CTRL | Qt::Key_S), &host);
        QSignalSpy selectAllSpy(&selectAll, &QShortcut::activated);
        QSignalSpy saveSpy(&save, &QShortcut::activated);
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        // Editing shortcuts belong to the text field
        QVERIFY(ButtonApp::focusField(window(), Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        ctrl(s_keyA);
        QTRY_COMPARE(m_app.keys().size(), 4);
        QTest::qWait(50);
        QCOMPARE(selectAllSpy.count(), 0);
        QTest::keyClick(&window(), Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(saveSpy.count(), 1);

        // The button comes after the text fields
        for (int i = 0; i < 10 && ButtonApp::hasTextFocus(window()); ++i) {
            sendTab(Qt::Key_Tab);
            m_app.waitForFrame();
        }
        QVERIFY(!ButtonApp::hasTextFocus(window()));
        QCOMPARE(QGuiApplication::focusWindow(), &window());
        QTest::keyClick(&window(), Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(selectAllSpy.count(), 1);
    }

    // API-005
    // WIN-008
    void startingDoesNotTakeFocus()
    {
        ButtonApp app;
        QVERIFY(app.run(Feature::Embedded));
        Host host(app.embedder().mainWindow());
        QVERIFY(host.showAndActivate());
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        QTest::qWait(300);
        QCOMPARE(QGuiApplication::focusWindow(), host.windowHandle());
        QVERIFY(host.before->hasFocus());

        // A click still gives it
        QVERIFY(ButtonApp::focusField(*host.flutter->flutterWindow(), Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), host.flutter->flutterWindow());
    }

    // API-005
    // WIN-008
    void focusRequestedByFlutter()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        // Another widget has it
        host.before->setFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), host.windowHandle());
        QTRY_COMPARE(m_app.lifecycle().last(), "inactive");
        m_app.requestTextFocus();
        QTest::qWait(300);
        QCOMPARE(QGuiApplication::focusWindow(), host.windowHandle());
        QVERIFY(host.before->hasFocus());
        QTRY_VERIFY(!ButtonApp::hasTextFocus(window()));

        // Nothing has it
        host.before->clearFocus();
        m_app.requestTextFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
    }

    // API-005
    // WIN-008
    void focusRequestedForAnotherView()
    {
        Host host(window());
        FlutterWindow *secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        const FlutterViewId id = secondary->id();
        host.layout()->addWidget(new FlutterWidget(*secondary));
        QVERIFY(host.showAndActivate());
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(id), 10000);
        verifyWorks(host);

        ButtonApp::click(*secondary, ButtonApp::center(*secondary));
        QTRY_COMPARE(QGuiApplication::focusWindow(), secondary);
        QTRY_COMPARE(m_app.clicks(id), 1);
        QTRY_VERIFY(!m_app.viewFocus().isEmpty() && m_app.viewFocus().last() == QString::number(id) + " focused undefined");

        // It's in the first view
        m_app.requestTextFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        QTRY_VERIFY(ButtonApp::hasTextFocus(window()));
    }

    // INPUT-011
    void unhandledKeysGoToTheParent()
    {
        KeyHost host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);
        QVERIFY(ButtonApp::focusField(window(), Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());

        // The field uses these, but not F5
        click(s_keyA);
        click({ Qt::Key_Left, 113, 0xff51, {} });
        click(s_f5);
        QTRY_COMPARE(host.keys, QStringList({ "press F5", "release F5" }));

        // X11 repeats are a release and a press
        host.keys.clear();
        ButtonApp::sendKey(window(), QEvent::KeyPress, s_f5);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, s_f5, {}, true);
        ButtonApp::sendKey(window(), QEvent::KeyPress, s_f5, {}, true);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, s_f5);
        QTRY_COMPARE(host.keys, QStringList({ "press F5", "press F5", "release F5" }));
    }

    // INPUT-011
    void unhandledEditingShortcut()
    {
        KeyHost host(window());
        QShortcut copy(QKeySequence(Qt::CTRL | Qt::Key_C), &host);
        QSignalSpy copySpy(&copy, &QShortcut::activated);
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        const ButtonApp::NativeKey keyC = { Qt::Key_C, 54, 'c', "\x03" };
        QVERIFY(ButtonApp::focusField(window(), Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
        ctrl(keyC);
        QTRY_VERIFY(host.keys.contains("release Control"));
        QCOMPARE(copySpy.count(), 0);

        // This one doesn't copy
        ButtonApp::click(window(), QPoint(10, 10));
        QTRY_VERIFY(!ButtonApp::hasTextFocus(window()));
        QVERIFY(ButtonApp::focusField(window(), Field::Delta));
        host.keys.clear();
        ctrl(keyC);
        QTRY_VERIFY(host.keys.contains("release Control"));
        QCOMPARE(copySpy.count(), 1);
        QVERIFY(!host.keys.contains("press C"));
        QVERIFY(!host.keys.contains("release C"));
    }

    // INPUT-011
    void handlerDestroysEmbedder()
    {
        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run(Feature::Embedded));
        KeyHost host(app->embedder().mainWindow());
        QVERIFY(host.showAndActivate());
        QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);
        FlutterWindow *flutterWindow = host.flutter->flutterWindow();
        QVERIFY(ButtonApp::focusField(*flutterWindow, Field::Single));
        QTRY_COMPARE(QGuiApplication::focusWindow(), flutterWindow);

        host.onKey = [&app] { app.reset(); };
        ButtonApp::sendKey(*flutterWindow, QEvent::KeyPress, s_f5);
        QTRY_VERIFY(!app);
        QVERIFY(!host.flutter->flutterWindow());
    }

    // API-005
    void destroyingWidgetRemovesSecondaryView()
    {
        Host host(window());
        QVERIFY(host.showAndActivate());
        verifyWorks(host);

        QPointer<FlutterWindow> secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        const FlutterViewId id = secondary->id();
        auto widget = std::make_unique<FlutterWidget>(*secondary);
        widget->show();
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(id), 10000);
        ButtonApp::click(*secondary, ButtonApp::center(*secondary));
        QTRY_COMPARE(m_app.clicks(id), 1);

        widget.reset();
        QTRY_VERIFY(!secondary);
        QVERIFY(!m_app.embedder().windowForId(id));

        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 2);
    }

    void destructionOrder_data()
    {
        QTest::addColumn<bool>("shown");
        QTest::addColumn<bool>("embedderFirst");

        QTest::newRow("embedder first") << true << true;
        QTest::newRow("widget first") << true << false;
        QTest::newRow("never shown, embedder first") << false << true;
        QTest::newRow("never shown, widget first") << false << false;
    }

    // API-005
    void destructionOrder()
    {
        QFETCH(bool, shown);
        QFETCH(bool, embedderFirst);

        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run(Feature::Embedded));
        auto host = std::make_unique<Host>(app->embedder().mainWindow());
        QPointer<FlutterWindow> flutterWindow = host->flutter->flutterWindow();
        if (shown) {
            QVERIFY(host->showAndActivate());
            QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);
        }

        if (embedderFirst) {
            app.reset();
            QVERIFY(!flutterWindow);
            QVERIFY(!host->flutter->flutterWindow());
            // These used the window
            host->resize(300, 300);
            host->flutter->setParent(nullptr);
            delete host->flutter;
        } else {
            host.reset();
            QVERIFY(flutterWindow);
            QVERIFY(!flutterWindow->isVisible());
        }
    }

private:
    static constexpr quint32 s_xkbA = 38;
    inline static const ButtonApp::NativeKey s_keyA = { Qt::Key_A, s_xkbA, 'a', "a" };

    inline static const ButtonApp::NativeKey s_f5 = { Qt::Key_F5, 71, 0xffc2, {} };

    void click(const ButtonApp::NativeKey &key) const
    {
        ButtonApp::sendKey(window(), QEvent::KeyPress, key);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, key);
    }

    /// Flutter tracks the control key itself, so the modifier alone isn't enough
    void ctrl(const ButtonApp::NativeKey &key) const
    {
        const ButtonApp::NativeKey control = { Qt::Key_Control, 37, 0xffe3, {} };
        ButtonApp::sendKey(window(), QEvent::KeyPress, control);
        ButtonApp::sendKey(window(), QEvent::KeyPress, key, Qt::ControlModifier);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, key, Qt::ControlModifier);
        ButtonApp::sendKey(window(), QEvent::KeyRelease, control, Qt::ControlModifier);
    }

    FlutterWindow &window() const
    {
        return m_app.embedder().mainWindow();
    }

    void verifyWorks(Host &host)
    {
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
        QTRY_COMPARE(imageColor(host), QColor(Qt::red));
        m_app.resetClicks();
        ButtonApp::click(window(), ButtonApp::center(window()));
        QTRY_COMPARE(m_app.clicks(0), 1);
        // Can come later than the click, and would undo the next setFocus()
        QTRY_COMPARE(QGuiApplication::focusWindow(), &window());
    }

    /// The color of the image button_app shows on the left, as seen in the top-level
    static QColor imageColor(const Host &host)
    {
        const QPoint pos = host.flutter->mapTo(&host, QPoint(32, host.flutter->height() / 2));
        const QImage image = host.screen()->grabWindow(host.winId()).toImage();
        return image.pixelColor((QPointF(pos) * image.devicePixelRatio()).toPoint());
    }

    static void sendTab(Qt::Key key)
    {
        const bool back = key == Qt::Key_Backtab;
        const ButtonApp::NativeKey native = { key, 23, back ? 0xfe20u : 0xff09u, "\t" };
        const Qt::KeyboardModifiers modifiers = back ? Qt::ShiftModifier : Qt::NoModifier;
        QWindow &window = *QGuiApplication::focusWindow();
        ButtonApp::sendKey(window, QEvent::KeyPress, native, modifiers);
        ButtonApp::sendKey(window, QEvent::KeyRelease, native, modifiers);
    }

    bool tabUntilFocused(Host &host, QWidget &target, Qt::Key key)
    {
        for (int i = 0; i < 20 && host.focusWidget() != &target; ++i) {
            const auto keys = m_app.keys().size();
            sendTab(key);
            if (!QTest::qWaitFor([&] { return m_app.keys().size() == keys + 2; }))
                return false;
        }
        return QTest::qWaitFor([&] { return target.hasFocus() && QGuiApplication::focusWindow() == host.windowHandle(); });
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestWidget>(argc, argv);
}

#include "tst_widget.moc"
