// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Gxde as GX

GX.GXAbstractDialog {
    id: editor
    required property var owner
    required property var original
    title: original ? qsTr("编辑账号") : qsTr("添加账号")
    frameWidth: Math.min(590, Screen.desktopAvailableWidth - 72)
    frameHeight: Math.min(650, Screen.desktopAvailableHeight - 76)

    readonly property var providers: owner.presets.filter(p => p.id !== "custom").concat([{id:"custom", label:qsTr("自定义服务商")}])
    readonly property var preset: providers[providerBox.currentIndex]
    readonly property var endpoints: typeof preset?.baseUrl === "string" ? [{url:preset.baseUrl}] : (preset?.baseUrl || [])
    readonly property var protocols: ["openai", "anthropic", "gemini"]
    readonly property var ids: Array.from(new Set(models.text.split(/[,，\n]/).map(s => s.trim()).filter(Boolean)))
    property var discoveredModels: []
    readonly property var metadata: (original?.models || []).map(model =>
        Object.assign({}, discoveredModels.find(entry => entry.id === model.id), model))
        .concat(discoveredModels, preset?.models || [])
    property var windows: ({})
    property var prices: ({})
    property string defaultId: ""
    property string editingWindow: ""
    property string problem: ""
    property bool fetching: false
    readonly property string target: ids.includes(editingWindow) ? editingWindow : defaultModel.currentText

    function choosePreset() {
        discoveredModels = []
        windows = Object.create(null)
        prices = Object.create(null)
        protocol.currentIndex = Math.max(0, protocols.indexOf(preset.protocol || "openai"))
        urlField.text = endpoints[0]?.url || ""
        if (!original || !nameField.text) nameField.text = preset.id === "custom" ? "" : preset.label
        models.text = (preset.models || []).map(m => m.id).join(", ")
    }
    Component.onCompleted: {
        const preferred = original?.providerId || "deepseek"
        let index = providers.findIndex(p => p.id === preferred)
        if (index < 0) index = original ? providers.length - 1 : 0
        providerBox.currentIndex = index
        choosePreset()
        if (original) {
            urlField.text = original.baseUrl
            nameField.text = original.name
            protocol.currentIndex = protocols.indexOf(original.protocol)
            models.text = original.models.map(m => m.id).join(", ")
            defaultId = original.model
        }
    }
    function fetchModels() {
        fetching = true
        owner.request("fetchAccountModels", [original.id], (result, error) => {
            fetching = false
            const upstream = result?.models || result || []
            const names = Array.isArray(upstream) ? upstream.map(v => typeof v === "string" ? v : v?.id).filter(Boolean) : []
            problem = error || (!names.length ? qsTr("未取得模型列表") : "")
            if (!problem) {
                discoveredModels = upstream.filter(value => typeof value === "object")
                models.text = Array.from(new Set(names)).join(", ")
            }
        })
    }
    function save() {
        problem = ""
        if (!nameField.text.trim()) problem = qsTr("请输入账号名称")
        else if (!/^https?:\/\/[^\s/?#]+(?:\/[^\s?#]*)?$/i.test(urlField.text.trim())) problem = qsTr("请输入有效的 HTTP 或 HTTPS 地址")
        else if (!original && !keyField.text.trim()) problem = qsTr("请输入 API Key")
        else if (!ids.length) problem = qsTr("请输入至少一个模型")
        if (problem) return
        const entries = []
        for (const id of ids) {
            const entry = Object.assign({}, metadata.find(m => m.id === id) || {id:id})
            const raw = windows[id]
            if (raw === "") delete entry.contextWindowSize
            else if (raw !== undefined) {
                if (!/^\d+$/.test(raw) || !Number.isSafeInteger(Number(raw)) || Number(raw) < 1) {
                    editingWindow = id
                    problem = qsTr("%1 的上下文窗口必须是正整数").arg(id)
                    return
                }
                entry.contextWindowSize = Number(raw)
            }
            if (Object.prototype.hasOwnProperty.call(prices, id)) {
                if (prices[id] === null) delete entry.pricing
                else entry.pricing = prices[id]
            }
            entries.push(entry)
        }
        const account = {name:nameField.text.trim(), providerId:preset.id, protocol:protocol.currentText,
            baseUrl:urlField.text.trim(), models:entries, model:defaultModel.currentText}
        if (original) account.id = original.id
        const activate = !owner.activeId
        owner.changeAccount("saveAccount", [account, keyField.text.trim()], (result, error) => {
            if (error) { problem = error; return }
            if (activate && result?.account?.id) owner.changeAccount("activateAccount", [result.account.id, ""])
            editor.close()
        })
    }

    GX.GXDialog {
        id: priceDialog
        objectName: "modelPricingDialog"
        property string modelId: ""
        property var draft: ({})
        readonly property bool valid: /^[A-Z]{3}$/.test(String(draft.currency || "").trim().toUpperCase())
            && ["input", "output"].every(key => String(draft[key] || "").trim() !== "")
            && ["input", "output", "cachedRead", "cachedWrite"].every(key =>
                !String(draft[key] || "").trim() || (Number.isFinite(Number(draft[key])) && Number(draft[key]) >= 0))
        transientParent: editor
        frameWidth: Math.min(460, Screen.desktopAvailableWidth - 48)
        title: qsTr("模型计费价格")
        text: modelId
        standardButtons: GX.Dialog.Cancel | GX.Dialog.Save
        closeButtonVisible: true
        function showFor(id) {
            modelId = id
            const price = Object.prototype.hasOwnProperty.call(editor.prices, id)
                ? editor.prices[id] : editor.metadata.find(model => model.id === id)?.pricing
            draft = {currency: price?.currency || "USD", input: String(price?.input ?? ""),
                output: String(price?.output ?? ""), cachedRead: String(price?.cachedRead ?? ""),
                cachedWrite: String(price?.cachedWrite ?? "")}
            open()
        }
        onOpened: {
            standardButton(GX.Dialog.Cancel).text = qsTr("取消")
            standardButton(GX.Dialog.Save).text = qsTr("保存")
            standardButton(GX.Dialog.Save).enabled = Qt.binding(() => priceDialog.valid)
        }
        onAccepted: {
            const price = {currency: String(draft.currency).trim().toUpperCase(),
                input: Number(draft.input), output: Number(draft.output)}
            for (const key of ["cachedRead", "cachedWrite"])
                if (String(draft[key]).trim()) price[key] = Number(draft[key])
            const next = Object.assign(Object.create(null), editor.prices)
            next[modelId] = price
            editor.prices = next
        }
        ColumnLayout {
            width: parent.width
            spacing: 10
            GX.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: String(editor.metadata.find(model => model.id === priceDialog.modelId)?.priceDescription || "")
                visible: text.length > 0
            }
            GX.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("单价以每百万 tokens 计。缓存价格留空时使用输入单价；上游报告的费用优先。")
            }
            Repeater {
                model: [
                    {key:"currency", label:qsTr("币种（ISO 代码）")},
                    {key:"input", label:qsTr("输入单价")},
                    {key:"output", label:qsTr("输出单价")},
                    {key:"cachedRead", label:qsTr("缓存读取单价")},
                    {key:"cachedWrite", label:qsTr("缓存写入单价")}
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    GX.Label { Layout.preferredWidth: 150; text: modelData.label; wrapMode: Text.Wrap }
                    GX.TextField {
                        Layout.fillWidth: true
                        Layout.minimumHeight: 32
                        text: priceDialog.draft[modelData.key] || ""
                        inputMethodHints: modelData.key === "currency" ? Qt.ImhLatinOnly : Qt.ImhFormattedNumbersOnly
                        onTextEdited: {
                            const next = Object.assign({}, priceDialog.draft)
                            next[modelData.key] = text
                            priceDialog.draft = next
                        }
                    }
                }
            }
            GX.Button {
                text: qsTr("恢复自动计费")
                onClicked: {
                    const next = Object.assign(Object.create(null), editor.prices)
                    next[priceDialog.modelId] = null
                    editor.prices = next
                    priceDialog.reject()
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 8
        GX.Label { text: editor.title; font.bold: true }
        Flickable {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: fields.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ColumnLayout {
                id: fields
                width: scroll.width - 8
                GX.Label { text: qsTr("服务商") }
                GX.ComboBox {
                    id: providerBox; Layout.fillWidth: true
                    model: editor.providers.map(p => p.label)
                    onActivated: editor.choosePreset()
                }
                GX.Label { text: qsTr("区域端点"); visible: editor.endpoints.length > 1 }
                GX.ComboBox {
                    Layout.fillWidth: true; visible: editor.endpoints.length > 1
                    model: editor.endpoints.map(e => e.label || e.url)
                    currentIndex: editor.endpoints.findIndex(e => e.url === urlField.text)
                    onActivated: index => urlField.text = editor.endpoints[index].url
                }
                GX.Label { text: qsTr("协议") }
                GX.ComboBox { id: protocol; model: editor.protocols; enabled: editor.preset?.id === "custom" }
                GX.Label { text: qsTr("接口地址") }
                GX.TextField { id: urlField; Layout.fillWidth: true; placeholderText: "https://api.example.com/v1" }
                GX.Label { text: qsTr("账号名称") }
                GX.TextField { id: nameField; Layout.fillWidth: true }
                GX.Label { text: "API Key" }
                GX.TextField {
                    id: keyField; Layout.fillWidth: true; echoMode: TextInput.Password
                    placeholderText: editor.original ? qsTr("留空保留已有密钥") : "API Key"
                }
                GX.Button {
                    readonly property string docs: editor.endpoints.find(e => e.url === urlField.text)?.documentationUrl || ""
                    visible: !!docs; text: qsTr("获取密钥说明"); onClicked: Qt.openUrlExternally(docs)
                }
                GX.Label { text: qsTr("模型列表（以逗号分隔）") }
                RowLayout {
                    Layout.fillWidth: true
                    GX.TextField { id: models; Layout.fillWidth: true }
                    GX.Button {
                        enabled: !!editor.original?.id && !editor.fetching
                        text: editor.fetching ? qsTr("读取中…") : qsTr("获取模型")
                        onClicked: editor.fetchModels()
                    }
                }
                GX.Label { text: qsTr("默认模型") }
                GX.ComboBox {
                    id: defaultModel; Layout.fillWidth: true; model: editor.ids
                    currentIndex: model.length ? Math.max(0, model.indexOf(editor.defaultId)) : -1
                    onActivated: index => editor.defaultId = model[index]
                }
                GX.Label { text: qsTr("上下文窗口（tokens）"); visible: editor.ids.length > 0 }
                RowLayout {
                    Layout.fillWidth: true; visible: editor.ids.length > 0
                    GX.ComboBox {
                        Layout.fillWidth: true; model: editor.ids
                        currentIndex: model.indexOf(editor.target)
                        onActivated: index => editor.editingWindow = model[index]
                    }
                    GX.TextField {
                        Layout.preferredWidth: 120
                        placeholderText: qsTr("Core 默认值")
                        inputMethodHints: Qt.ImhDigitsOnly
                        text: editor.windows[editor.target] ?? String(editor.metadata.find(m => m.id === editor.target)?.contextWindowSize ?? "")
                        onTextEdited: {
                            const next = Object.assign(Object.create(null), editor.windows)
                            next[editor.target] = text.trim()
                            editor.windows = next
                        }
                    }
                }
                GX.Button {
                    text: qsTr("计费价格…")
                    enabled: editor.ids.length > 0
                    onClicked: priceDialog.showFor(editor.target)
                }
            }
        }
        GX.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: editor.problem; visible: !!text }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            GX.Button { text: qsTr("取消"); onClicked: editor.close() }
            GX.Button { text: qsTr("保存"); highlighted: true; enabled: !editor.owner.changingAccount; onClicked: editor.save() }
        }
    }
}
