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
    required property url pageUrl
    required property var bootstrapScript

    width: 1000
    height: 700
    minimumWidth: 760
    minimumHeight: 520
    title: qsTranslate("WebChatWindow", "小埃同学")
    titlebar.backgroundTransparent: window.windowBackground.isSet
    titlebar.iconName: Qt.application.name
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
    }

    Component.onCompleted: {
        applyScheme()
        channel.registerObject("appearance", appearance)
        channel.registerObject("chat", bridge)
        view.userScripts.insert(bootstrapScript)
        view.url = pageUrl
    }

    property var settingsWindow: null
    property int nextSettingsRequest: 0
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
            allocateId: () => --window.nextSettingsRequest
            onClosed: {
                window.settingsWindow = null
                destroy()
            }
        }
    }
    Connections {
        target: window.bridge
        function onSettingsRequested() { window.showSettings() }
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
        visible: window.visible && window.visibility !== Window.Minimized
        backgroundColor: appearance.backdrop ? "transparent" : GX.GxdePalette.window
        focus: true
        webChannel: channel
        settings.javascriptCanAccessClipboard: true
        onNewWindowRequested: request => Qt.openUrlExternally(request.requestedUrl)
        onLoadingChanged: info => {
            if (info.status === WebEngineView.LoadStartedStatus)
                window.bridge.pageReset()
        }
    }
}
