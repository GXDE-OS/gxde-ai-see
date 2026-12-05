// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Gxde as GX

ColumnLayout {
    id: root
    objectName: "skillSettings"
    required property var owner
    property var records: []
    property string scope: "user"
    property string status: ""
    property int pendingRequests: 0
    readonly property bool busy: pendingRequests > 0
    spacing: 12
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    function scopedArgs(extra) {
        const args = {scope: root.scope}
        if (root.scope === "workspace") args.workspace = root.owner.workspace
        return Object.assign(args, extra)
    }
    function request(action, args, done) {
        const identity = root.scope + "\n" + root.owner.workspace
        pendingRequests++
        status = ""
        owner.request("skills", [action, scopedArgs(args)], (result, error) => {
            pendingRequests--
            if (identity !== root.scope + "\n" + root.owner.workspace) return
            if (error) status = error
            done(result, error)
        })
    }
    function reload() {
        request("list", {}, (result, error) => { records = error ? [] : result.skills || [] })
    }
    function edit() {
        const editor = registration.createObject(root, {transientParent: root.owner.dialogParent})
        editor.open()
    }
    function confirmRemove(record) {
        const prompt = confirmation.createObject(root, {record: record, transientParent: root.owner.dialogParent})
        prompt.open()
    }
    function setEnabled(record, enabled) {
        request("setEnabled", {name: record.name, enabled}, (result, error) => { if (!error) reload() })
    }
    function remove(record) {
        request("remove", {name: record.name}, (result, error) => { if (!error) reload() })
    }
    Component.onCompleted: reload()
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        enabled: !root.busy
        GX.ComboBox {
            id: scopePicker
            currentIndex: root.scope === "workspace" ? 1 : 0
            Layout.fillWidth: true
            model: root.owner.workspace ? [qsTr("全局 Skills"), qsTr("当前工作区 Skills")] : [qsTr("全局 Skills")]
            onActivated: index => { root.scope = index === 0 ? "user" : "workspace"; root.reload() }
        }
        GX.Button { text: qsTr("刷新"); onClicked: root.reload() }
        GX.Button {
            text: qsTr("注册 Skill")
            objectName: "registerSkill"
            onClicked: root.edit()
        }
    }
    GX.Label {
        Layout.fillWidth: true
        text: qsTr("注册或修改后，已有会话将在下一轮加载 Skills。")
        wrapMode: Text.Wrap
        opacity: 0.65
    }
    GX.Label { Layout.fillWidth: true; text: root.status; textFormat: Text.PlainText; wrapMode: Text.Wrap; visible: text !== "" }
    Item {
        Layout.fillWidth: true
        objectName: "skillListArea"
        Layout.fillHeight: true
        Layout.minimumHeight: 120
        ListView {
            id: list
            anchors.fill: parent
            clip: true
            spacing: 10
            model: root.records
            enabled: !root.busy
            GX.ScrollBar.vertical: GX.ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                width: list.width - 10
                height: content.implicitHeight + 24
                radius: 8
                color: GX.GxdeTheme.isDark ? "#16ffffff" : "#09000000"
                ColumnLayout {
                    id: content
                    anchors {left: parent.left; right: parent.right; top: parent.top; margins: 12}
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        GX.Label { Layout.fillWidth: true; text: row.modelData.name; textFormat: Text.PlainText; font.bold: true; elide: Text.ElideRight }
                        GX.CheckBox { text: qsTr("启用"); checked: row.modelData.enabled; onClicked: root.setEnabled(row.modelData, checked) }
                        GX.Button {
                            text: qsTr("移除")
                            enabled: row.modelData.managed
                            onClicked: root.confirmRemove(row.modelData)
                        }
                    }
                    GX.Label { Layout.fillWidth: true; text: row.modelData.description; textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight }
                    GX.Label { Layout.fillWidth: true; text: row.modelData.location; textFormat: Text.PlainText; elide: Text.ElideMiddle; opacity: 0.55 }
                }
            }
        }
        GX.Label { anchors.centerIn: parent; text: qsTr("暂无已注册的 Skills"); visible: !root.busy && root.records.length === 0 && root.status === ""; opacity: 0.6 }
        GX.BusyIndicator { anchors.centerIn: parent; running: root.busy; visible: running }
    }
    Component {
        id: registration
        GX.GXDialog {
            id: editor
            title: qsTr("注册 Skill")
            frameWidth: Math.min(560, Screen.desktopAvailableWidth - 96)
            standardButtons: GX.Dialog.NoButton
            closeButtonVisible: !root.busy
            closeOnEscape: !root.busy
            property string errorText: ""
            onClosed: destroy()
            ColumnLayout {
                width: parent.width
                spacing: 12
                GX.Label { Layout.fillWidth: true; text: qsTr("支持包含 SKILL.md 的文件夹、.skill 文件和 Git 仓库地址。"); wrapMode: Text.Wrap }
                GX.TextField { id: source; objectName: "skillSource"; Layout.fillWidth: true; placeholderText: qsTr("本地路径或 Git 地址"); enabled: !root.busy; selectByMouse: true }
                GX.TextField { id: subpath; Layout.fillWidth: true; placeholderText: qsTr("仓库子目录（可选）"); enabled: !root.busy; selectByMouse: true }
                RowLayout {
                    enabled: !root.busy
                    spacing: 8
                    GX.Button { text: qsTr("选择文件夹"); onClicked: root.owner.request("pickSkillSource", [true], (path, error) => { if (!error && path) source.text = path }) }
                    GX.Button { text: qsTr("选择文件"); onClicked: root.owner.request("pickSkillSource", [false], (path, error) => { if (!error && path) source.text = path }) }
                }
                GX.Label { Layout.fillWidth: true; text: editor.errorText; textFormat: Text.PlainText; wrapMode: Text.Wrap; visible: text !== "" }
                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: 8
                    GX.Button { text: qsTr("取消"); enabled: !root.busy; onClicked: editor.close() }
                    GX.Button {
                        objectName: "installSkill"
                        text: qsTr("注册")
                        highlighted: true
                        enabled: !root.busy && source.text.trim() !== ""
                        onClicked: {
                            const args = {source: source.text.trim()}
                            if (subpath.text.trim()) args.subpath = subpath.text.trim()
                            root.request("install", args, (result, error) => {
                            if (error) { editor.errorText = error; return }
                            root.reload()
                            editor.close()
                            })
                        }
                    }
                }
            }
        }
    }
    Component {
        id: confirmation
        GX.GXDialog {
            id: prompt
            objectName: "removeSkillDialog"
            required property var record
            title: qsTr("移除 Skill？")
            text: qsTr("将移除已安装的 Skill 文件，原始来源不受影响。")
            frameWidth: 420
            closeButtonVisible: true
            standardButtons: GX.Dialog.Cancel | GX.Dialog.Discard
            onOpened: {
                prompt.standardButton(GX.Dialog.Cancel).text = qsTr("取消")
                prompt.standardButton(GX.Dialog.Discard).text = qsTr("移除")
            }
            onClicked: button => {
                if (button !== prompt.standardButton(GX.Dialog.Discard)) return
                root.remove(prompt.record)
                prompt.close()
            }
            onClosed: destroy()
        }
    }
}
