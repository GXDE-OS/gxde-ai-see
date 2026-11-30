// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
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
    titlebar.iconName: Qt.application.name
    titlebar.autoHideOnFullscreen: true
    backgroundActionVisible: false
    aboutDialog.description: qsTranslate("WebChatWindow", "GXDE 桌面的 AI 助手：传送门、内容工厂、待办与对话。")

    Component.onCompleted: {
        channel.registerObject("chat", bridge)
        view.userScripts.insert(bootstrapScript)
        view.url = pageUrl
    }

    titlebar.menu: GX.Menu {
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
