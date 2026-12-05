// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Gxde as GX

FocusScope {
    id: root
    anchors.fill: parent
    property bool ready: false
    Component.onCompleted: ready = true
    function refresh() { if (ready) manager.reload() }
    required property var bridge
    required property var allocateId
    required property var dialogParent
    property string workspace: ""
    property var callbacks: ({})
    function request(method, args, done) {
        const id = allocateId()
        callbacks[id] = done
        bridge[method](id, ...args)
    }
    onWorkspaceChanged: {
        if (!ready) return
        manager.scope = "user"
        manager.reload()
    }
    Connections {
        target: root.bridge
        function onReplied(id, result, error) {
            const callback = root.callbacks[id]
            if (!callback) return
            delete root.callbacks[id]
            callback(result, error)
        }
    }
    // The shared web frame paints the right panel's background and rounded edge.
    MouseArea {
        anchors.fill: parent
        onPressed: root.forceActiveFocus()
        onWheel: wheel => { wheel.accepted = true }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 16
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        GX.Label {
            text: qsTr("技能管理")
            font.pixelSize: 18
            font.bold: true
        }
        SkillSettings {
            id: manager
            Layout.fillWidth: true
            Layout.fillHeight: true
            owner: root
        }
    }
}
