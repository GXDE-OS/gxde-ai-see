// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtCore
import QtQuick.Controls.Gxde as GX
import QtWebChannel
import QtWebEngine

GX.GXMainWindow {
    id: window
    required property var bridge
    required property var memoryManager
    required property url pageUrl
    required property var bootstrapScript

    width: Math.min(900, Screen.desktopAvailableWidth - 48)
    height: Math.min(620, Screen.desktopAvailableHeight - 48)
    minimumWidth: 760
    minimumHeight: 520
    title: qsTranslate("WebChatWindow", "小埃同学")
    titlebar.backgroundTransparent: window.windowBackground.isSet
    titlebar.iconName: Qt.application.name
    // 主题里查不到 gxde-ai-see 时（例如图标缓存过期或主题不完整），
    // 回退到安装目录里的图标文件，保证标题栏仍然有图标。
    titlebar.iconSource: "file:///usr/share/icons/hicolor/256x256/apps/gxde-ai-see.png"
    titlebar.autoHideOnFullscreen: true
    aboutDialog.description: qsTranslate("WebChatWindow", "GXDE 桌面的 AI 助手：传送门、内容工厂、待办与对话。")

    // The tray reuses this window. Closing its native surface would detach
    // the compositor from the WebEngine page that stays alive in the background.
    onClosing: event => {
        event.accepted = false
        window.hide()
    }

    Settings {
        id: preferences
        category: "ChatAppearance"
        property string scheme: "system"
        onSchemeChanged: window.applyScheme()
    }

    function applyScheme() {
        if (preferences.scheme === "system")
            GX.GxdeTheme.followSystem = true
        else
            GX.GxdeTheme.isDark = preferences.scheme === "dark"
    }

    QtObject {
        id: appearance
        readonly property bool dark: GX.GxdeTheme.isDark
        readonly property bool backdrop: window.windowBackground.isSet
        readonly property bool away: !window.visible || window.visibility === Window.Minimized
    }

    Component.onCompleted: {
        applyScheme()
        channel.registerObject("appearance", appearance)
        channel.registerObject("chat", bridge)
        view.userScripts.insert(bootstrapScript)
        view.url = pageUrl
    }

    property var settingsWindow: null
    property string activePanel: "chat"
    readonly property bool skillsActive: activePanel === "skills"
    readonly property bool memoryActive: activePanel === "memory"
    property int nextNativeRequest: 0
    property bool memoryLoaded: false
    function showMemory(sidebarWidth, animated) {
        panelSidebarWidth = Math.max(0, sidebarWidth)
        panelAnimationDuration = animated ? 220 : 0
        memoryLoaded = true
        activePanel = "memory"
        if (memoryPanel.item) memoryPanel.item.refresh()
    }
    property bool skillsLoaded: false
    property string skillsWorkspace: ""
    property int panelSidebarWidth: 240
    property int panelAnimationDuration: 220
    function showSkills(workspace, sidebarWidth, animated) {
        const changedWorkspace = skillsWorkspace !== (workspace || "")
        skillsWorkspace = workspace || ""
        panelSidebarWidth = Math.max(0, sidebarWidth)
        panelAnimationDuration = animated ? 220 : 0
        skillsLoaded = true
        activePanel = "skills"
        if (skillsPanel.item && !changedWorkspace) skillsPanel.item.refresh()
    }
    function showConversation(animated) {
        panelAnimationDuration = animated ? 220 : 0
        activePanel = "chat"
        view.forceActiveFocus()
    }
    function showSettings() {
        if (!settingsWindow)
            settingsWindow = settingsComponent.createObject(window)
        settingsWindow.open()
    }
    Component {
        id: settingsComponent
        ChatSettingsWindow {
            bridge: window.bridge
            transientParent: window
            allocateId: () => --window.nextNativeRequest
            onClosed: {
                window.settingsWindow = null
                destroy()
            }
        }
    }
    Connections {
        target: window.bridge
        function onWorkspaceDialogRequested(callId, deleting, path, name, count) {
            const dialog = workspaceDialog.createObject(window, {
                deleting, path, name, count, transientParent: window
            })
            dialog.accepted.connect(() => window.bridge.replied(callId, dialog.answer, ""))
            dialog.rejected.connect(() => window.bridge.replied(callId, "", ""))
            dialog.open()
        }
        function onHistoryDialogRequested(callId, code, count) {
            const dialog = historyDialog.createObject(window, { code, count, transientParent: window })
            dialog.accepted.connect(() => window.bridge.replied(callId, { confirmed: true, files: dialog.rollbackFiles }, ""))
            dialog.rejected.connect(() => window.bridge.replied(callId, { confirmed: false, files: false }, ""))
            dialog.open()
        }
        function onSettingsRequested() { window.showSettings() }
        function onSkillsRequested(workspace, sidebarWidth, animated) { window.showSkills(workspace, sidebarWidth, animated) }
        function onConversationRequested(animated) { window.showConversation(animated) }
        function onMemoryRequested(sidebarWidth, animated) { window.showMemory(sidebarWidth, animated) }
    }

    Component {
        id: workspaceDialog
        GX.GXDialog {
            id: prompt
            required property bool deleting
            required property string path
            required property string name
            required property int count
            readonly property string answer: deleting ? name : field.text.trim()
            title: deleting ? qsTr("删除工作区？") : qsTr("重命名工作区")
            closeButtonVisible: true
            frameWidth: Math.min(460, Screen.desktopAvailableWidth - 48)
            readonly property int actionButton: deleting ? GX.Dialog.Discard : GX.Dialog.Ok
            standardButtons: GX.Dialog.Cancel | actionButton
            onClicked: button => {
                if (deleting && button === standardButton(GX.Dialog.Discard)) accept()
            }
            onOpened: {
                const cancel = standardButton(GX.Dialog.Cancel)
                const ok = standardButton(actionButton)
                cancel.text = qsTr("取消")
                ok.text = deleting ? qsTr("确认删除") : qsTr("重命名")
                ok.enabled = Qt.binding(() => prompt.answer.length > 0)
                if (deleting) cancel.forceActiveFocus()
                else { field.forceActiveFocus(); field.selectAll() }
            }
            onClosed: destroy()
            GX.Label {
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: prompt.deleting
                    ? qsTr("删除「%1」将永久删除该工作区内的全部 %2 个会话，无法撤销。磁盘上的文件夹和文件会保留。").arg(prompt.name).arg(prompt.count)
                    : qsTr("工作区名称")
            }
            GX.TextField {
                id: field
                width: parent.width
                visible: !prompt.deleting
                text: prompt.name
                onAccepted: if (prompt.answer) prompt.accept()
            }
            GX.Label {
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: prompt.path
            }
        }
    }

    Component {
        id: historyDialog
        GX.GXDialog {
            id: historyPrompt
            required property bool code
            required property int count
            readonly property bool rollbackFiles: code && revertFiles.checked
            title: qsTr("回退会话历史？")
            closeButtonVisible: true
            frameWidth: Math.min(480, Screen.desktopAvailableWidth - 48)
            standardButtons: GX.Dialog.Cancel | GX.Dialog.Ok
            onOpened: {
                standardButton(GX.Dialog.Cancel).text = qsTr("取消")
                standardButton(GX.Dialog.Ok).text = qsTr("确认回退")
                standardButton(GX.Dialog.Cancel).forceActiveFocus()
            }
            onClosed: destroy()
            GX.Label {
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: qsTr("将移除此处开始的 %1 条消息。回退后可以编辑并重新发送。").arg(historyPrompt.count)
            }
            GX.CheckBox {
                id: revertFiles
                visible: historyPrompt.code
                checked: true
                text: qsTr("同时回滚文件改动")
            }
            GX.Label {
                width: parent.width
                visible: historyPrompt.code
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: qsTr("仅撤销已记录的工作区文件改动；冲突时保留文件和历史。忽略文件、工作区外文件、后台进程及外部服务不在回滚范围内。")
            }
        }
    }

    titlebar.menu: GX.Menu {
        GX.MenuItem {
            text: qsTr("设置")
            onTriggered: window.showSettings()
        }
        GX.Menu {
            title: qsTr("外观")
            GX.MenuItem {
                text: qsTr("跟随系统")
                checkable: true
                autoExclusive: true
                checked: preferences.scheme === "system"
                onTriggered: preferences.scheme = "system"
            }
            GX.MenuItem {
                text: qsTr("浅色")
                checkable: true
                autoExclusive: true
                checked: preferences.scheme === "light"
                onTriggered: preferences.scheme = "light"
            }
            GX.MenuItem {
                text: qsTr("深色")
                checkable: true
                autoExclusive: true
                checked: preferences.scheme === "dark"
                onTriggered: preferences.scheme = "dark"
            }
        }
        GX.MenuItem {
            text: qsTranslate("WebChatWindow", "重启 GXDE AI Core")
            onTriggered: window.bridge.restartCore()
        }
    }

    WebChannel { id: channel }

    WebEngineView {
        id: view
        objectName: "chatWebView"
        anchors.fill: parent
        // Stays visible with the window hidden: Chromium drops the picture of a
        // hidden page after a while, and the window would come back black.  The
        // page saves work by itself, see appearance.away.
        backgroundColor: appearance.backdrop ? "transparent" : GX.GxdePalette.window
        focus: window.activePanel === "chat"
        webChannel: channel
        settings.javascriptCanAccessClipboard: true
        onNewWindowRequested: request => Qt.openUrlExternally(request.requestedUrl)
        onLoadingChanged: info => {
            if (info.status === WebEngineView.LoadStartedStatus) {
                window.activePanel = "chat"
                window.bridge.pageReset()
            }
        }
    }
    Loader {
        id: skillsPanel
        anchors.fill: parent
        anchors.leftMargin: Qt.application.layoutDirection === Qt.RightToLeft ? 0 : window.panelSidebarWidth
        anchors.rightMargin: Qt.application.layoutDirection === Qt.RightToLeft ? window.panelSidebarWidth : 0
        active: window.skillsLoaded
        opacity: window.skillsActive ? 1 : 0
        visible: opacity > 0
        enabled: window.skillsActive
        focus: window.skillsActive
        Behavior on opacity { NumberAnimation { duration: window.panelAnimationDuration; easing.type: Easing.OutCubic } }
        transform: Translate {
            y: window.skillsActive ? 0 : 8
            Behavior on y { NumberAnimation { duration: window.panelAnimationDuration; easing.type: Easing.OutCubic } }
        }
        sourceComponent: ChatSkillsPanel {
            bridge: window.bridge
            allocateId: () => --window.nextNativeRequest
            workspace: window.skillsWorkspace
            dialogParent: window
        }
    }
    Loader {
        id: memoryPanel
        anchors.fill: parent
        anchors.leftMargin: Qt.application.layoutDirection === Qt.RightToLeft ? 0 : window.panelSidebarWidth
        anchors.rightMargin: Qt.application.layoutDirection === Qt.RightToLeft ? window.panelSidebarWidth : 0
        active: window.memoryLoaded
        opacity: window.memoryActive ? 1 : 0
        visible: opacity > 0
        enabled: window.memoryActive
        focus: window.memoryActive
        Behavior on opacity { NumberAnimation { duration: window.panelAnimationDuration; easing.type: Easing.OutCubic } }
        transform: Translate {
            y: window.memoryActive ? 0 : 8
            Behavior on y { NumberAnimation { duration: window.panelAnimationDuration; easing.type: Easing.OutCubic } }
        }
        sourceComponent: ChatMemoryPanel {
            manager: window.memoryManager
            allocateId: () => --window.nextNativeRequest
            dialogParent: window
        }
    }

}
