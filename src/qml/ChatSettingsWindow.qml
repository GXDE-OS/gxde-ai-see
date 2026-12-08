// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Gxde as GX

GX.GXSettingsDialog {
    id: root
    required property var bridge
    required property var allocateId
    title: qsTr("设置")
    frameWidth: Math.min(840, Screen.desktopAvailableWidth - 72)
    frameHeight: Math.min(640, Screen.desktopAvailableHeight - 76)
    readonly property int fieldWidth: frameWidth - 260
    readonly property int controlHeight: 32
    property var callbacks: ({})
    property var accounts: []
    property var presets: []
    property string activeId: ""
    property string selectedId: ""
    readonly property var active: accounts.find(a => a.id === activeId)
    readonly property var selected: accounts.find(a => a.id === selectedId) || active || accounts[0]
    property var keys: []
    property bool advancedKeys: false
    property string accountBillingText: ""
    property bool queryingBilling: false
    onSelectedChanged: accountBillingText = ""
    property string accountStatus: ""
    property string keyStatus: ""
    property string generalStatus: ""
    property bool accountsReady: false
    property bool changingAccount: false
    property bool changingKey: false

    function request(method, args, done) {
        const id = allocateId()
        callbacks[id] = done
        bridge[method](id, ...args)
    }
    function loadAccounts() {
        request("listAccounts", [], (list, error) => {
            accountsReady = !error
            if (error) { accountStatus = error; return }
            accounts = list.accounts || []
            presets = list.presets || []
            activeId = list.activeAccountId || ""
        })
    }
    function changeAccount(method, args, done) {
        changingAccount = true
        accountStatus = ""
        request(method, args, (result, error) => {
            changingAccount = false
            accountStatus = error
            if (done) done(result, error)
        })
    }
    function edit(original) {
        const editor = editorComponent.createObject(root, { original: original })
        editor.open()
    }
    Component {
        id: editorComponent
        AccountEditor {
            owner: root
            transientParent: root
            onClosed: destroy()
        }
    }
    Connections {
        target: root.bridge
        function onReplied(callId, result, error) {
            const callback = root.callbacks[callId]
            if (!callback) return
            delete root.callbacks[callId]
            callback(result, error)
        }
        function onAccountsChanged() { root.loadAccounts() }
    }
    onOpened: {
        const current = bridge.settings()
        setValue("general.chat.sendOnEnter", current.sendOnEnter !== false)
        setValue("general.chat.restoreLastMode", current.restoreLastMode !== false)
        setValue("general.chat.portal", current.portalEnabled)
        setValue("general.chat.mcp", current.mcpServers)
        setValue("general.chat.prompt", current.systemPrompt)
        loadAccounts()
        request("listSearchKeys", [], (result, error) => {
            keyStatus = error
            if (!error) keys = result.providers
        })
    }
    settings: ({groups: [
        {key:"accounts", name:qsTr("模型账号"), groups:[{key:"providers", options:[{key:"list",type:"accounts"}]}]},
        {key:"search", name:qsTr("联网搜索"), groups:[{key:"keys", options:[{key:"providers",type:"keys"}]}]},
        {key:"general", name:qsTr("通用设置"), groups:[{key:"chat", options:[
            {key:"sendOnEnter",type:"checkbox",text:qsTr("回车发送消息（关闭后用 Ctrl+Enter）"),default:true},
            {key:"restoreLastMode",type:"checkbox",text:qsTr("启动时恢复上次的 Chat / Code 模式"),default:true},
            {key:"portal",type:"checkbox",text:qsTr("拖拽时唤起传送门"),default:true},
            {key:"mcp",type:"multiline",label:qsTr("MCP 服务器（JSON 数组）"),default:""},
            {key:"prompt",type:"multiline",label:qsTr("额外系统提示词"),default:""},
            {key:"save",type:"save"}
        ]}]}
    ]})
    delegates: ({ accounts: accountsPanel, keys: keysPanel, multiline: textEditor, save: savePanel })

    Component {
        id: accountsPanel
        ColumnLayout {
            required property var dialog
            required property var option
            width: root.fieldWidth
            spacing: 10
            GX.ComboBox {
                Layout.minimumHeight: root.controlHeight
                Layout.fillWidth: true
                model: root.accounts.map(a => (a.id === root.activeId ? "✓ " : "") + a.name + " · " + a.model)
                currentIndex: root.accounts.indexOf(root.selected)
                onActivated: index => root.selectedId = root.accounts[index].id
                Accessible.name: qsTr("模型账号")
            }
            RowLayout {
                spacing: 8
                enabled: root.accountsReady && !root.changingAccount
                GX.Button { Layout.minimumHeight: root.controlHeight; text: qsTr("添加"); onClicked: root.edit(null) }
                GX.Button { Layout.minimumHeight: root.controlHeight; text: qsTr("编辑"); enabled: !!root.selected; onClicked: root.edit(root.selected) }
                GX.Button {
                    Layout.minimumHeight: root.controlHeight
                    text: qsTr("删除"); enabled: !!root.selected && root.selected.id !== root.activeId
                    onClicked: root.changeAccount("deleteAccount", [root.selected.id])
                }
                GX.Button {
                    Layout.minimumHeight: root.controlHeight
                    text: qsTr("设为默认"); enabled: !!root.selected && root.selected.id !== root.activeId
                    onClicked: root.changeAccount("activateAccount", [root.selected.id, ""])
                }
            }
            GX.Label {
                Layout.topMargin: 6
                text: qsTr("当前模型")
                visible: !!root.active
            }
            GX.ComboBox {
                Layout.minimumHeight: root.controlHeight
                Layout.fillWidth: true
                Layout.bottomMargin: 18
                visible: !!root.active
                enabled: !root.changingAccount
                model: root.active ? root.active.models.map(m => m.id) : []
                currentIndex: model.indexOf(root.active?.model)
                onActivated: index => root.changeAccount("activateAccount", [root.active.id, model[index]])
            }
            GX.Button {
                text: qsTr("查询账号用量")
                Layout.minimumHeight: root.controlHeight
                enabled: !!root.selected && !root.queryingBilling
                onClicked: {
                    const id = root.selected.id
                    root.queryingBilling = true
                    root.request("accountBilling", [id], (result, error) => {
                        root.queryingBilling = false
                        if (root.selected?.id !== id) return
                        const format = value => Number(value.amount).toLocaleString(Qt.locale(), 'f', 6) + " " + (value.unit || qsTr("上游单位"))
                        root.accountBillingText = error || (result?.status === "available"
                            ? [result.used ? qsTr("账号累计 %1").arg(format(result.used)) : "",
                               result.remaining ? qsTr("账号余额 %1").arg(format(result.remaining)) : "",
                               ...(result.quotas || []).map(quota => (quota.window === "5h" ? qsTr("5小时额度") : quota.window === "week" ? qsTr("每周额度") : qsTr("每月额度")) + " · " + qsTr("套餐已用 %1%").arg(quota.usedPercent))].filter(Boolean).join(" · ")
                            : qsTr("端点未提供可用计费查询"))
                    })
                }
            }
            GX.Label {
                Layout.fillWidth: true
                Layout.bottomMargin: 16
                text: root.accountBillingText
                textFormat: Text.PlainText
                visible: text.length > 0
                wrapMode: Text.Wrap
            }
            GX.Label {
                Layout.fillWidth: true; wrapMode: Text.Wrap
                text: root.accountStatus || (!root.accountsReady ? qsTr("正在读取账号…") :
                    !root.accounts.length ? qsTr("尚未添加模型账号") : "")
                visible: text.length > 0
            }
        }
    }
    Component {
        id: keysPanel
        ColumnLayout {
            required property var dialog
            required property var option
            width: root.fieldWidth
            spacing: 12
            GX.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("留空即可：联网搜索会使用当前模型账号的 API Key（DeepSeek、DashScope 等支持该回退）。")
            }
            GX.Button {
                Layout.minimumHeight: root.controlHeight
                text: root.advancedKeys ? qsTr("收起其它服务商") : qsTr("高级：配置其它服务商")
                onClicked: root.advancedKeys = !root.advancedKeys
            }
            Repeater {
                model: root.keys
                delegate: ColumnLayout {
                    id: keyRow
                    required property int index
                    required property var modelData
                    visible: root.advancedKeys
                    spacing: 6
                    Layout.bottomMargin: index === root.keys.length - 1 ? 18 : 0
                    property bool saved: modelData.saved
                    Layout.fillWidth: true
                    function update(value) {
                        root.changingKey = true
                        root.request("updateSearchKey", [modelData.id, value], (_, error) => {
                            root.changingKey = false
                            root.keyStatus = error
                            if (!error) { saved = !!value; secret.clear() }
                        })
                    }
                    GX.Label { text: ({gemini:"Google (Gemini)", dashscope:"千问 (DashScope)", deepseek:"DeepSeek", exa:"Exa", perplexity:"Perplexity"})[keyRow.modelData.id] || keyRow.modelData.id }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        enabled: !root.changingKey
                        GX.TextField {
                            id: secret
                            Layout.minimumHeight: root.controlHeight
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            placeholderText: keyRow.saved ? qsTr("已保存，输入新密钥可替换") : "API Key"
                        }
                        GX.Button { Layout.minimumHeight: root.controlHeight; text: qsTr("保存"); enabled: !!secret.text.trim(); onClicked: keyRow.update(secret.text.trim()) }
                        GX.Button { Layout.minimumHeight: root.controlHeight; text: qsTr("清除"); enabled: keyRow.saved; onClicked: keyRow.update("") }
                    }
                }
            }
            GX.Label { Layout.fillWidth: true; text: root.keyStatus; visible: !!text; wrapMode: Text.Wrap }
        }
    }
    Component {
        id: textEditor
        ColumnLayout {
            required property var dialog
            required property var option
            id: editor
            width: root.fieldWidth
            spacing: 8
            GX.Label { Layout.topMargin: 12; text: editor.option.label }
            GX.TextArea {
                Layout.fillWidth: true
                Layout.minimumHeight: 100
                wrapMode: TextEdit.Wrap
                text: root.value(editor.option.key) || ""
                onTextChanged: if (activeFocus) root.setValue(editor.option.key, text)
            }
        }
    }
    Component {
        id: savePanel
        ColumnLayout {
            required property var dialog
            required property var option
            width: root.fieldWidth
            GX.Label { Layout.fillWidth: true; text: root.generalStatus; visible: !!text; wrapMode: Text.Wrap }
            GX.Button {
                Layout.topMargin: 12
                Layout.minimumHeight: root.controlHeight
                text: qsTr("保存通用设置")
                highlighted: true
                onClicked: {
                    root.generalStatus = root.bridge.saveSettings({
                        sendOnEnter:root.value("general.chat.sendOnEnter") !== false,
                        restoreLastMode:root.value("general.chat.restoreLastMode") !== false,
                        portalEnabled:root.value("general.chat.portal"), mcpServers:root.value("general.chat.mcp"),
                        systemPrompt:root.value("general.chat.prompt")
                    })
                    if (!root.generalStatus) root.close()
                }
            }
        }
    }
}
