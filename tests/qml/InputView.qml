/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/
import QtQuick

Item {
    id: root
    property alias first: first
    property alias second: second
    property alias flickable: flickable
    property bool acceptWheel: true
    readonly property bool hovered: hoverHandler.hovered
    readonly property point hoverPos: hoverHandler.point.position
    property string keyLog
    property int shortcuts: 0

    HoverHandler { id: hoverHandler }

    TextInput {
        id: first
        width: 100; height: 20
        activeFocusOnTab: true
        Keys.onPressed: event => {
            root.keyLog += `press ${event.key};`
            event.accepted = false
        }
        Keys.onReleased: event => root.keyLog += `release ${event.key};`
    }
    TextInput {
        id: second
        y: 20; width: 100; height: 20
        activeFocusOnTab: true
    }
    Item {
        objectName: "nothing"
        y: 40; width: 100; height: 60
    }
    MouseArea {
        objectName: "hand"
        x: 100; width: 100; height: 100
        cursorShape: Qt.PointingHandCursor
    }
    Flickable {
        id: flickable
        y: 100; width: 200; height: 100
        contentHeight: 244 // Two wheel steps
        interactive: root.acceptWheel
        boundsBehavior: Flickable.StopAtBounds
    }

    Shortcut {
        sequence: "Ctrl+J"
        onActivated: ++root.shortcuts
    }

    Component.onCompleted: probe.item = root
}
