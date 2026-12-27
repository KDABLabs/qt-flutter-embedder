/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"
#include "FlutterItem.h"

#include <QCursor>
#include <QOpenGLContext>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSignalSpy>

using namespace KDAB;
using Feature = Embedder::Feature;
using Field = ButtonApp::Field;

static constexpr char s_qml[] = R"(
import QtQuick
import KDAB.Flutter

Window {
    id: root
    width: 600; height: 700
    property int savedCount: 0
    property int selectAllCount: 0
    property int unusedKeys: 0
    property alias flutter: flutter
    property alias before: before
    property alias after: after
    property alias overlay: overlay

    Shortcut { sequence: "Ctrl+S"; onActivated: ++root.savedCount }
    Shortcut { sequence: "Ctrl+A"; onActivated: ++root.selectAllCount }

    Item {
        anchors.fill: parent
        Keys.onPressed: event => { if (event.key === Qt.Key_F5) ++root.unusedKeys }

        TextInput {
            id: before
            width: parent.width; height: 30
            activeFocusOnTab: true; focus: true
            // Otherwise a click reads a QElapsedTimer that wasn't started, which UBSan reports inside Qt
            selectByMouse: false
        }
        FlutterItem {
            id: flutter
            y: 30; width: parent.width; height: parent.height - 60
        }
        TextInput { id: after; anchors.bottom: parent.bottom; width: parent.width; height: 30; activeFocusOnTab: true }
    }
    Rectangle { id: overlay; anchors.fill: parent; color: "blue"; opacity: 0.5; visible: false }
}
)";

/// A Flutter view between two text inputs
class Scene
{
public:
    explicit Scene(FlutterWindow *view)
    {
        QQmlComponent component(&m_engine);
        component.setData(s_qml, {});
        m_window.reset(qobject_cast<QQuickWindow *>(component.create()));
        if (!m_window)
            qFatal() << component.errors();
        flutter().setFlutterWindow(view);
    }

    bool show()
    {
        m_window->show();
        m_window->requestActivate();
        return QTest::qWaitForWindowActive(m_window.get());
    }

    QQuickWindow &window() const { return *m_window; }
    FlutterItem &flutter() const { return *item<FlutterItem>("flutter"); }
    QQuickItem &before() const { return *item<QQuickItem>("before"); }
    QQuickItem &after() const { return *item<QQuickItem>("after"); }
    QQuickItem &overlay() const { return *item<QQuickItem>("overlay"); }
    int count(const char *name) const { return m_window->property(name).toInt(); }

    /// Maps from the view to the window
    QPoint map(QPointF pos) const { return flutter().mapToScene(pos).toPoint(); }

    void click(QPointF pos) const { QTest::mouseClick(m_window.get(), Qt::LeftButton, {}, map(pos)); }
    void clickButton() const { click({ flutter().width() / 2, flutter().height() / 2 }); }

    QColor color(QPointF pos) const
    {
        const QImage image = m_window->grabWindow();
        return image.pixelColor((QPointF(map(pos)) * image.devicePixelRatio()).toPoint());
    }

    /// The color of the image button_app shows on the left
    QColor imageColor() const { return color({ 32, flutter().height() / 2 }); }

private:
    template<typename T>
    T *item(const char *name) const
    {
        return qobject_cast<T *>(m_window->property(name).value<QObject *>());
    }

    QQmlEngine m_engine;
    std::unique_ptr<QQuickWindow> m_window;
};

/// The tests share one engine, except for the ones about rendering and destruction
class TestQuick : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        FlutterItem::registerQmlType();
        QVERIFY(m_app.run(Embedder::Features(Feature::MultiWindow) | Feature::Offscreen));
    }

    void init()
    {
        m_app.resetClicks();
        m_app.resetKeys();
        m_app.resetPointers();
    }

    void rendering_data()
    {
        QTest::addColumn<Embedder::Features>("features");

        QTest::newRow("gl") << Embedder::Features(Feature::GL);
        QTest::newRow("gles") << Embedder::Features(Feature::GLES);
        QTest::newRow("gl-multiwindow") << (Embedder::Features(Feature::GL) | Feature::MultiWindow);
        QTest::newRow("impeller-gl") << (Embedder::Features(Feature::GL) | Feature::Impeller);
        QTest::newRow("impeller-multiwindow") << (Embedder::Features(Feature::GL) | Feature::Impeller | Feature::MultiWindow);
    }

    // API-006
    void rendering()
    {
        QFETCH(Embedder::Features, features);

        ButtonApp app;
        QVERIFY(app.run(features | Feature::Offscreen));
        Scene scene(&app.embedder().mainWindow());
        QVERIFY(scene.show());
        QTRY_VERIFY_WITH_TIMEOUT(app.isReady(0), 30000);
        QTRY_COMPARE(scene.imageColor(), QColor(Qt::red));

        // Not upside down: the fourth field is gray, and is at the top
        const qreal x = scene.flutter().width() / 2;
        const qreal y = 36 * 3 + 18;
        QCOMPARE(scene.color({ x, y }), QColor(0x9e, 0x9e, 0x9e));
        QVERIFY(scene.color({ x, scene.flutter().height() - y }) != QColor(0x9e, 0x9e, 0x9e));

        QVERIFY(!app.embedder().mainWindow().isVisible());
    }

    // API-006
    void resizing()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);

        // The button is centered, so it only gets the click if Flutter knows the new size
        scene.window().resize(900, 400);
        QTRY_COMPARE(scene.flutter().width(), 900);
        QTRY_COMPARE(view().size(), QSize(900, 340));
        verifyWorks(scene);
    }

    // API-006
    void composedWithTheScene()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);

        scene.overlay().setVisible(true);
        const QColor mixed = scene.imageColor();
        QVERIFY(qAbs(mixed.red() - 128) <= 2 && mixed.green() == 0 && qAbs(mixed.blue() - 128) <= 2);
        scene.overlay().setVisible(false);

        // The clicks go through the same transform
        scene.flutter().setScale(0.5);
        scene.flutter().setRotation(90);
        verifyWorks(scene);
    }

    // API-006
    void visibility()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);
        QTRY_VERIFY(m_app.lifecycle().last() != "hidden");

        scene.flutter().setVisible(false);
        QTRY_COMPARE(m_app.lifecycle().last(), "hidden");
        scene.flutter().setVisible(true);
        verifyWorks(scene);

        scene.window().close();
        QTRY_COMPARE(m_app.lifecycle().last(), "hidden");
        QVERIFY(scene.show());
        verifyWorks(scene);
    }

    // API-006
    void hoverAndCursor()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);
        m_app.resetPointers();

        QTest::mouseMove(&scene.window(), scene.map({ 200, 500 }));
        QTest::mouseMove(&scene.window(), scene.map(ButtonApp::fieldCenter(view(), Field::Single)));
        QTRY_VERIFY(!m_app.pointers({ "hover" }).isEmpty());
        QTRY_COMPARE(m_app.pointers({ "hover" }).last().pos, QPointF(ButtonApp::fieldCenter(view(), Field::Single)));
        QTRY_COMPARE(scene.flutter().cursor().shape(), Qt::IBeamCursor);

        QTest::mouseMove(&scene.window(), QPoint(100, 10));
        QTRY_COMPARE(m_app.pointers({ "exit" }).size(), 1);
    }

    // API-006
    void lostMouseGrabIsNotAClick()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);
        m_app.resetClicks();

        const QPoint button = scene.map(QPointF(scene.flutter().width() / 2, scene.flutter().height() / 2));
        QTest::mousePress(&scene.window(), Qt::LeftButton, {}, button);
        scene.flutter().ungrabMouse();
        QTest::mouseRelease(&scene.window(), Qt::LeftButton, {}, button);
        QTest::qWait(200);
        QCOMPARE(m_app.clicks(0), 0);

        verifyWorks(scene);
    }

    // API-006
    void typingGoesToTheFocusedSide()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);

        QVERIFY(focusField(scene, Field::Single));
        QVERIFY(scene.flutter().hasActiveFocus());
        const QString previous = m_app.text(Field::Single).text;
        sendKey(scene, s_keyA);
        QTRY_COMPARE(m_app.text(Field::Single).text, previous + "a");

        QInputMethodEvent ime;
        ime.setCommitString("é");
        QCoreApplication::sendEvent(QGuiApplication::focusObject(), &ime);
        QTRY_COMPARE(m_app.text(Field::Single).text, previous + "aé");
        QCOMPARE(scene.before().property("text"), QString());

        QTest::mouseClick(&scene.window(), Qt::LeftButton, {}, QPoint(10, 10));
        QTRY_VERIFY(scene.before().hasActiveFocus());
        QTRY_VERIFY(!ButtonApp::hasTextFocus(view()));
        sendKey(scene, s_keyA);
        QTRY_COMPARE(scene.before().property("text"), "a");
        QCOMPARE(m_app.text(Field::Single).text, previous + "aé");
    }

    // API-006
    void tabMovesFocusInAndOut()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);
        scene.before().forceActiveFocus();

        m_app.resetViewFocus();
        sendKey(scene, s_tab);
        QTRY_VERIFY(scene.flutter().hasActiveFocus());
        QTRY_VERIFY(m_app.viewFocus().contains("0 focused forward"));
        QVERIFY(tabUntilFocused(scene, scene.after(), s_tab) > 1);

        m_app.resetViewFocus();
        sendKey(scene, s_backtab, Qt::ShiftModifier);
        QTRY_VERIFY(scene.flutter().hasActiveFocus());
        QTRY_VERIFY(m_app.viewFocus().contains("0 focused backward"));
        QVERIFY(tabUntilFocused(scene, scene.before(), s_backtab) > 1);
    }

    // API-006
    // INPUT-011
    void keysNotUsedByFlutter()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);
        QVERIFY(focusField(scene, Field::Single));

        sendKey(scene, { Qt::Key_F5, 71, 0xffc2, {} });
        QTRY_COMPARE(scene.count("unusedKeys"), 1);

        // Editing shortcuts belong to the text field
        QTest::keyClick(&scene.window(), Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(scene.count("savedCount"), 1);
        // Flutter ignores the modifier flags, it needs the key
        const ButtonApp::NativeKey control = { Qt::Key_Control, 37, 0xffe3, {} };
        ButtonApp::sendKey(scene.window(), QEvent::KeyPress, control);
        sendKey(scene, { Qt::Key_A, 38, 'a', "\x01" }, Qt::ControlModifier);
        ButtonApp::sendKey(scene.window(), QEvent::KeyRelease, control, Qt::ControlModifier);
        QTest::qWait(100);
        QCOMPARE(scene.count("selectAllCount"), 0);
    }

    // API-006
    // WIN-008
    void flutterDoesNotTakeTheFocus()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);
        scene.before().forceActiveFocus();
        QTRY_VERIFY(!ButtonApp::hasTextFocus(view()));

        m_app.requestTextFocus();
        QTest::qWait(100);
        QVERIFY(scene.before().hasActiveFocus());
        QVERIFY(!ButtonApp::hasTextFocus(view()));
    }

    // API-006
    void movesToAnotherItem()
    {
        Scene first(&view());
        QVERIFY(first.show());
        verifyWorks(first);

        Scene second(&view());
        QVERIFY(!first.flutter().flutterWindow());
        QVERIFY(second.show());
        verifyWorks(second);
        QTRY_VERIFY(first.imageColor() != QColor(Qt::red));
    }

    // API-006
    void severalViews()
    {
        Scene scene(&view());
        QVERIFY(scene.show());
        verifyWorks(scene);

        QPointer<FlutterWindow> secondary = m_app.embedder().addWindow();
        QVERIFY(secondary);
        const FlutterViewId id = secondary->id();
        auto item = std::make_unique<FlutterItem>(scene.window().contentItem());
        item->setFlutterWindow(secondary);
        item->setPosition({ 50, 100 });
        item->setSize({ 400, 400 });
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(id), 10000);

        m_app.resetClicks();
        QTRY_COMPARE(secondary->size(), QSize(400, 400));
        QTest::qWait(100);
        QTest::mouseClick(&scene.window(), Qt::LeftButton, {}, item->mapToScene({ 200, 200 }).toPoint());
        QTRY_COMPARE(m_app.clicks(id), 1);
        QCOMPARE(m_app.clicks(0), 0);

        item.reset();
        QTRY_VERIFY(!secondary);
        QVERIFY(!m_app.embedder().windowForId(id));
        verifyWorks(scene);
    }

    void destructionOrder_data()
    {
        QTest::addColumn<bool>("shown");
        QTest::addColumn<bool>("embedderFirst");

        QTest::newRow("embedder first") << true << true;
        QTest::newRow("item first") << true << false;
        QTest::newRow("never shown, embedder first") << false << true;
        QTest::newRow("never shown, item first") << false << false;
    }

    // API-006
    void destructionOrder()
    {
        QFETCH(bool, shown);
        QFETCH(bool, embedderFirst);

        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run(Feature::Offscreen));
        auto scene = std::make_unique<Scene>(&app->embedder().mainWindow());
        if (shown) {
            QVERIFY(scene->show());
            QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);
            QTRY_COMPARE(scene->imageColor(), QColor(Qt::red));
        }

        if (embedderFirst) {
            app.reset();
            QVERIFY(!scene->flutter().flutterWindow());
            if (shown) {
                QTRY_VERIFY(scene->imageColor() != QColor(Qt::red));
                scene->clickButton();
            }
        } else {
            scene.reset();
            QTest::qWait(50);
        }
    }

    // API-006
    void needsAnOffscreenView()
    {
        Embedder embedder(Feature::Embedded);
        FlutterItem item;
        QTest::ignoreMessage(QtWarningMsg, "FlutterItem: the Embedder needs Feature::Offscreen");
        item.setFlutterWindow(&embedder.mainWindow());
        QVERIFY(!item.flutterWindow());
    }

private:
    inline static const ButtonApp::NativeKey s_keyA = { Qt::Key_A, 38, 'a', "a" };
    inline static const ButtonApp::NativeKey s_tab = { Qt::Key_Tab, 23, 0xff09, "\t" };
    inline static const ButtonApp::NativeKey s_backtab = { Qt::Key_Backtab, 23, 0xfe20, "\t" };

    FlutterWindow &view() const
    {
        return m_app.embedder().mainWindow();
    }

    void verifyWorks(Scene &scene)
    {
        QTRY_VERIFY_WITH_TIMEOUT(m_app.isReady(0), 30000);
        QTRY_COMPARE(scene.imageColor(), QColor(Qt::red));
        m_app.resetClicks();
        scene.clickButton();
        QTRY_COMPARE(m_app.clicks(0), 1);
    }

    bool focusField(Scene &scene, Field field) const
    {
        scene.click(ButtonApp::fieldCenter(view(), field));
        return QTest::qWaitFor([this] { return ButtonApp::hasTextFocus(view()); });
    }

    static void sendKey(Scene &scene, const ButtonApp::NativeKey &key, Qt::KeyboardModifiers modifiers = {})
    {
        ButtonApp::sendKey(scene.window(), QEvent::KeyPress, key, modifiers);
        ButtonApp::sendKey(scene.window(), QEvent::KeyRelease, key, modifiers);
    }

    /// Returns how many times it had to be pressed, 0 if it never got there
    static int tabUntilFocused(Scene &scene, QQuickItem &target, const ButtonApp::NativeKey &key)
    {
        for (int i = 1; i <= 20; ++i) {
            sendKey(scene, key, key.qtKey == Qt::Key_Backtab ? Qt::ShiftModifier : Qt::NoModifier);
            if (QTest::qWaitFor([&target] { return target.hasActiveFocus(); }, 100))
                return i;
        }
        return 0;
    }

    ButtonApp m_app;
};

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    return runFlutterTest<TestQuick>(argc, argv);
}

#include "tst_quick.moc"
