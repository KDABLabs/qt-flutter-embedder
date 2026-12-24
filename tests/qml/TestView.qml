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
    property color topColor: "green"
    property color bottomColor: "blue"
    property alias flickable: flickable
    property string mouseLog
    property string touchLog
    property bool animated: false
    readonly property point pointerPos: pointHandler.point.scenePosition

    Rectangle { width: parent.width; height: parent.height / 2; color: root.topColor }
    Rectangle { y: parent.height / 2; width: parent.width; height: parent.height / 2; color: root.bottomColor }

    // Changes pixels all the time
    Rectangle {
        anchors.centerIn: parent
        width: 10; height: 10; color: "black"
        visible: root.animated
        NumberAnimation on rotation { running: root.animated; from: 0; to: 360; duration: 1000; loops: Animation.Infinite }
    }

    MouseArea {
        width: parent.width; height: parent.height / 2
        acceptedButtons: Qt.AllButtons
        onPressed: mouse => root.mouseLog += `press ${mouse.button} ${mouse.x},${mouse.y};`
        onPositionChanged: mouse => root.mouseLog += "move;"
        onReleased: root.mouseLog += "release;"
        onClicked: root.mouseLog += "click;"
        onDoubleClicked: root.mouseLog += "doubleclick;"
        onCanceled: root.mouseLog += "cancel;"
    }

    MultiPointTouchArea {
        y: parent.height / 2; width: parent.width / 2; height: parent.height / 2
        mouseEnabled: false
        onPressed: points => root.touchLog += `press ${points.length} ${points[0].x},${points[0].y};`
        onReleased: points => root.touchLog += `release ${points.length};`
        onCanceled: points => root.touchLog += `cancel ${points.length};`
    }

    Flickable {
        id: flickable
        x: parent.width / 2; y: parent.height / 2; width: parent.width / 2; height: parent.height / 2
        contentHeight: 1000
        acceptedButtons: Qt.LeftButton
        PointHandler { id: pointHandler }
    }

    Component.onCompleted: probe.item = root
}
