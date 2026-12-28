// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#include "chatbridge.h"
#include <QSettings>
#include "translation_loader/translation_loader.h"
#include <QLocale>

#include "chatclient.h"
#include "chattitler.h"
#include "config.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QPointer>
#include <QSaveFile>
#include <QUuid>
#include <QGuiApplication>
#include <QWindow>
#include <QWebEngineScript>

#include <utility>

namespace {

/* Runs before the page's own scripts: connects the channel and hands the
 * "chat" object to the page as window.gxdeBridge (a promise). */
constexpr auto kBootstrap = R"(
window.gxdeBridge = new Promise(function (resolve) {
    new QWebChannel(qt.webChannelTransport, function (channel) {
        const appearance = channel.objects.appearance;
        function applyAppearance() {
            document.documentElement.dataset.gxdeScheme = appearance.dark ? 'dark' : 'light';
            document.documentElement.toggleAttribute('data-gxde-backdrop', appearance.backdrop);
            if (document.body)
                document.body.toggleAttribute('data-ds-dark-theme', appearance.dark);
        }
        function applyAway() {
            if (!document.documentElement) return;
            document.documentElement.toggleAttribute('data-gxde-away', appearance.away);
            window.dispatchEvent(new Event('gxde-away'));
        }
        appearance.awayChanged.connect(applyAway);
        appearance.darkChanged.connect(applyAppearance);
        appearance.backdropChanged.connect(applyAppearance);
        if (document.readyState === 'loading')
            document.addEventListener('DOMContentLoaded', applyAppearance, { once: true });
        if (document.documentElement)
            applyAppearance();
        resolve(channel.objects.chat);
    });
});
)";

QString readResource(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("ChatBridge: cannot read %s", qPrintable(path));
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

} // namespace

ChatBridge::ChatBridge(QObject *parent)
    : QObject(parent)
    , m_titler(new ChatTitler(this))
    , m_storePath(Config::instance()->dataDir() + QStringLiteral("/chat.json"))
{
    m_mode = Config::instance()->get(QStringLiteral("chat/approvalMode"), QStringLiteral("default")).toString();
    if (!ChatClient::modeIds().contains(m_mode)) m_mode = QStringLiteral("default");
    connect(AiCore::instance(), &AiCore::accountsChanged, this, &ChatBridge::accountsChanged);
}

ChatClient *ChatBridge::clientFor(const QString &conversationId)
{
    if (auto *existing = m_clients.value(conversationId)) return existing;
    auto *client = new ChatClient(this);
    m_clients.insert(conversationId, client);
    client->setMode(m_mode);
    connect(client, &ChatClient::plan, this, [this, conversationId](const QJsonArray &entries) {
        Q_EMIT plan(conversationId, entries);
    });
    connect(client, &ChatClient::delta, this, [this, conversationId](const QString &text) {
        Q_EMIT delta(conversationId, text);
    });
    connect(client, &ChatClient::settingFailed, this, &ChatBridge::settingFailed);
    connect(client, &ChatClient::contextUsage, this, [this, conversationId](qint64 used, qint64 size, const QJsonObject &cost) {
        Q_EMIT contextUsage(conversationId, used, size, cost);
    });
    connect(client, &ChatClient::streamState, this, [this, conversationId](const QString &id, const QString &phase) {
        Q_EMIT streamState(conversationId, id, phase);
    });
    connect(client, &ChatClient::thought, this, [this, conversationId](const QString &text) {
        Q_EMIT thought(conversationId, text);
    });
    connect(client, &ChatClient::toolCall, this,
            [this, conversationId](const QString &id, const QString &title, const QString &kind,
                   const QString &status, const QJsonValue &content, const QJsonValue &rawInput) {
                Q_EMIT toolCall(conversationId, id, title, kind, status, content, rawInput);
            });
    connect(client, &ChatClient::permissionRequested, this,
            [this, conversationId](const QString &key, const AiCorePermission &request) {
                QJsonArray options;
                for (const QJsonObject &option : request.options) {
                    options.append(option);
                }
                m_permissionOwners.insert(key, conversationId);
                m_revealConversation = conversationId;
                Q_EMIT permissionRequested(conversationId, key, request.toolCall, options, request.questions);

                QString title = request.toolCall.value(QStringLiteral("title")).toString();
                if (title.trimmed().isEmpty()) {
                    title = request.toolCall.value(QStringLiteral("kind")).toString();
                }
                Q_EMIT permissionPending(title.trimmed());
            });
    connect(client, &ChatClient::permissionDropped, this, [this](const QString &key) {
        m_permissionOwners.remove(key);
        Q_EMIT permissionDropped(key);
    });
    connect(client, &ChatClient::activity, this, [this, conversationId]() {
        Q_EMIT activity(conversationId);
    });
    connect(client, &ChatClient::finished, this, [this, conversationId](const QString &reason) {
        endTurn(conversationId, reason);
    });
    connect(client, &ChatClient::failed, this, [this, conversationId](const QString &error) {
        m_running.remove(conversationId);
        Q_EMIT failed(conversationId, error);
        Q_EMIT busyChanged();
    });
    return client;
}

QWebEngineScript ChatBridge::bootstrapScript()
{
    QWebEngineScript script;
    script.setName(QStringLiteral("gxde-bridge"));
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    QSettings translations(QStringLiteral(":/translations/translation.conf"),
                           gxde::see::TranslationLoader::SettingsFormat());
    QJsonObject dictionary;
    for (const QString &key : translations.allKeys()) {
        const QString source = key.left(key.lastIndexOf(QLatin1Char('/')));
        dictionary.insert(source, QCoreApplication::translate("WebChat", source.toUtf8().constData()));
    }
    const QString bootstrapTranslations = QStringLiteral("window.gxdeTranslations = %1;\n")
        .arg(QString::fromUtf8(QJsonDocument(dictionary).toJson(QJsonDocument::Compact)));
    script.setSourceCode(bootstrapTranslations
                         + QStringLiteral("window.gxdeLanguage = '%1';\n").arg(QLocale().bcp47Name())
                         + readResource(QStringLiteral(":/qtwebchannel/qwebchannel.js"))
                         + QString::fromUtf8(kBootstrap));
    return script;
}

QString ChatBridge::mode() const
{
    return m_mode;
}

void ChatBridge::setMode(const QString &modeId)
{
    /* notify even when the mode stays: the page has already cached what it
     * assigned, the signal hands it back the real value */
    if (ChatClient::modeIds().contains(modeId)) {
        m_mode = modeId;
        Config::instance()->set(QStringLiteral("chat/approvalMode"), modeId);
        Config::instance()->sync();
        for (auto *client : std::as_const(m_clients)) client->setMode(modeId);
    }
    Q_EMIT modeChanged();
}

void ChatBridge::ask(const QString &text, const QStringList &files)
{
    if (!m_pageReady) {
        m_pendingAsks.append({ text, files });
        return;
    }
    Q_EMIT askRequested(text, files);
}

void ChatBridge::ready()
{
    m_pageReady = true;
    const auto pending = std::exchange(m_pendingAsks, {});
    for (const auto &[text, files] : pending) {
        Q_EMIT askRequested(text, files);
    }
}

QJsonArray ChatBridge::modes() const
{
    QJsonArray result;
    for (const QString &id : ChatClient::modeIds()) {
        result.append(QJsonObject{ { QStringLiteral("id"), id },
                                   { QStringLiteral("label"), ChatClient::modeLabel(id) } });
    }
    return result;
}

void ChatBridge::send(const QString &conversationId, const QJsonArray &history,
                      const QString &providerAccountId, const QString &model, const QString &effort, const QString &workspace, bool code)
{
    if (conversationId.isEmpty() || m_running.contains(conversationId)) return;

    QVector<ChatMessage> messages;
    messages.reserve(history.size());
    for (const QJsonValue &value : history) {
        const QJsonObject object = value.toObject();
        messages.append({ object.value(QStringLiteral("role")).toString(),
                          object.value(QStringLiteral("content")).toString() });
    }

    m_running.insert(conversationId);
    m_revealConversation = conversationId;
    Q_EMIT busyChanged();
    clientFor(conversationId)->send(conversationId, messages, { providerAccountId, model, effort }, workspace, code);
}

void ChatBridge::rewindHistory(int callId, const QString &conversationId, const QString &workspace, int messageIndex, bool files)
{
    auto done = replyTo(callId);
    if (m_running.contains(conversationId)) {
        done({}, tr("请先停止当前会话。"));
        return;
    }
    AiCore::instance()->call(QStringLiteral("gxde-ai-core/history/rewind"), {
        { QStringLiteral("cwd"), workspace.isEmpty() ? AiCore::workspace() : workspace },
        { QStringLiteral("conversationId"), conversationId },
        { QStringLiteral("messageIndex"), messageIndex },
        { QStringLiteral("files"), files }
    }, [this, conversationId, done](const QJsonValue &result, const QString &error) {
        if (error.isEmpty()) forget(conversationId);
        done(result, error);
    });
}

void ChatBridge::retry(const QString &conversationId, int messageCount)
{
    if (conversationId.isEmpty() || m_running.contains(conversationId)) return;
    m_running.insert(conversationId);
    m_revealConversation = conversationId;
    Q_EMIT busyChanged();
    clientFor(conversationId)->retry(conversationId, messageCount);
}

void ChatBridge::summarizeTitle(int callId, const QString &question, const QString &answer,
                                const QString &providerAccountId, const QString &model)
{
    m_titler->summarize(question, answer, { providerAccountId, model }, replyTo(callId));
}

void ChatBridge::cancel(const QString &conversationId)
{
    if (!m_running.contains(conversationId)) return;
    if (auto *client = m_clients.value(conversationId)) client->cancel();
    endTurn(conversationId, QStringLiteral("cancelled"));
}

void ChatBridge::cancelAll()
{
    const auto running = m_running.values();
    for (const QString &id : running) cancel(id);
}

void ChatBridge::forget(const QString &conversationId)
{
    cancel(conversationId);
    // Keep the client alive for outstanding RPC callbacks; only discard its session.
    if (auto *client = m_clients.value(conversationId)) client->forget(conversationId);
}

void ChatBridge::resetSessions()
{
    for (auto *client : std::as_const(m_clients)) client->resetSessions();
}

void ChatBridge::setEffort(const QString &conversationId, const QString &effort)
{
    if (auto *client = m_clients.value(conversationId)) client->setEffort(conversationId, effort);
}

void ChatBridge::answerPermission(const QString &key, const QString &optionId, const QJsonObject &answers)
{
    if (auto *client = m_clients.value(m_permissionOwners.take(key)))
        client->answerPermission(key, optionId, answers);
}

QJsonObject ChatBridge::loadConversations() const
{
    QFile file(m_storePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool ChatBridge::saveConversations(const QJsonObject &store)
{
    QSaveFile file(m_storePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(store).toJson(QJsonDocument::Indented));
    return file.commit();
}

void ChatBridge::listAccounts(int callId)
{
    AiCore::instance()->listAccounts(replyTo(callId));
}

void ChatBridge::accountBilling(int callId, const QString &accountId)
{
    QJsonObject params;
    if (!accountId.isEmpty()) params.insert(QStringLiteral("accountId"), accountId);
    AiCore::instance()->call(QStringLiteral("gxde-ai-core/auth/providers/billing"), params, replyTo(callId));
}

void ChatBridge::currentAccount(int callId)
{
    AiCore::instance()->currentAccount(replyTo(callId));
}

void ChatBridge::skills(int callId, const QString &action, const QJsonObject &arguments)
{
    if (!QStringList{"list", "install", "remove", "setEnabled"}.contains(action)) {
        replyTo(callId)({}, QStringLiteral("Invalid skill action"));
        return;
    }
    AiCore::instance()->call(QStringLiteral("gxde-ai-core/skills/") + action, arguments, replyTo(callId));
}

void ChatBridge::pickSkillSource(int callId, bool directory)
{
    QWindow *owner = QGuiApplication::focusWindow();
    auto *dialog = new QFileDialog(nullptr, tr("注册 Skill"), QDir::homePath());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFileMode(directory ? QFileDialog::Directory : QFileDialog::ExistingFile);
    if (directory) dialog->setOption(QFileDialog::ShowDirsOnly);
    else dialog->setNameFilter(QStringLiteral("Skill (*.skill SKILL.md)"));
    dialog->winId();
    dialog->windowHandle()->setTransientParent(owner);
    connect(dialog, &QDialog::finished, this, [this, dialog, callId](int result) {
        replyTo(callId)(result == QDialog::Accepted ? dialog->selectedFiles().value(0) : QString(), {});
    });
    dialog->open();
}

void ChatBridge::listSearchKeys(int callId)
{
    AiCore::instance()->call(QStringLiteral("gxde-ai-core/search/keys/list"), {}, replyTo(callId));
}

void ChatBridge::updateSearchKey(int callId, const QString &provider, const QString &key)
{
    AiCore::instance()->call(QStringLiteral("gxde-ai-core/search/keys/update"),
        { { QStringLiteral("provider"), provider },
          { QStringLiteral("key"), key.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(key) } },
        replyTo(callId));
}

void ChatBridge::saveAccount(int callId, const QJsonObject &account, const QString &apiKey)
{
    AiCore::instance()->saveAccount(account, apiKey, replyTo(callId));
}

void ChatBridge::deleteAccount(int callId, const QString &id)
{
    AiCore::instance()->deleteAccount(id, replyTo(callId));
}

void ChatBridge::activateAccount(int callId, const QString &id, const QString &model)
{
    AiCore::instance()->activateAccount(id, model, replyTo(callId));
}

QJsonObject ChatBridge::settings() const
{
    Config *config = Config::instance();
    return { { QStringLiteral("mcpServers"),
               config->get(QStringLiteral("chat/mcpServers")).toString() },
             { QStringLiteral("systemPrompt"),
               config->get(QStringLiteral("chat/systemPrompt")).toString() },
             { QStringLiteral("sendOnEnter"),
               config->getBool(QStringLiteral("chat/sendOnEnter"), true) },
             { QStringLiteral("portalEnabled"),
               config->getBool(QStringLiteral("portal/enabled"), true) },
             { QStringLiteral("restoreLastMode"),
               config->getBool(QStringLiteral("ui/restoreLastMode"), true) },
             { QStringLiteral("lastMode"),
               config->get(QStringLiteral("ui/lastMode")).toString() },
             { QStringLiteral("lastWorkspace"),
               config->get(QStringLiteral("ui/lastWorkspace")).toString() } };
}

QString ChatBridge::saveSettings(const QJsonObject &settings)
{
    const QString mcp = settings.value(QStringLiteral("mcpServers")).toString().trimmed();
    if (!mcp.isEmpty() && !QJsonDocument::fromJson(mcp.toUtf8()).isArray()) {
        return tr("MCP 配置不是合法的 JSON 数组");
    }
    const QString systemPrompt = settings.value(QStringLiteral("systemPrompt")).toString();

    Config *config = Config::instance();
    const bool changed = config->get(QStringLiteral("chat/mcpServers")).toString() != mcp ||
                         config->get(QStringLiteral("chat/systemPrompt")).toString() != systemPrompt;
    config->set(QStringLiteral("chat/mcpServers"), mcp);
    config->set(QStringLiteral("chat/systemPrompt"), systemPrompt);
    if (settings.contains(QStringLiteral("sendOnEnter"))) {
        config->set(QStringLiteral("chat/sendOnEnter"),
                    settings.value(QStringLiteral("sendOnEnter")).toBool(true));
    }
    /* 传送门快捷入口：拖拽时是否唤起面板（App::onDragStarted 每次实时读取） */
    if (settings.contains(QStringLiteral("portalEnabled"))) {
        config->set(QStringLiteral("portal/enabled"),
                    settings.value(QStringLiteral("portalEnabled")).toBool(true));
    }
    if (settings.contains(QStringLiteral("restoreLastMode"))) {
        config->set(QStringLiteral("ui/restoreLastMode"),
                    settings.value(QStringLiteral("restoreLastMode")).toBool(true));
    }
    config->sync();

    /* sessions get MCP servers and instructions when they start */
    if (changed) {
        resetSessions();
    }
    return QString();
}

void ChatBridge::saveUiState(const QString &mode, const QString &workspace)
{
    Config *config = Config::instance();
    const QString value = mode == QLatin1String("code") ? QStringLiteral("code")
                                                       : QStringLiteral("chat");
    if (config->get(QStringLiteral("ui/lastMode")).toString() == value &&
        config->get(QStringLiteral("ui/lastWorkspace")).toString() == workspace) {
        return;
    }
    config->set(QStringLiteral("ui/lastMode"), value);
    config->set(QStringLiteral("ui/lastWorkspace"), workspace);
    config->sync();
}

bool ChatBridge::workspaceExists(const QString &path) const
{
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo info(path);
    return info.isDir() && info.isReadable();
}

void ChatBridge::restartCore()
{
    cancelAll();
    AiCore::instance()->stop();
    Q_EMIT coreRestarted();
}

QString ChatBridge::saveImage(const QString &base64)
{
    const QImage image = QImage::fromData(QByteArray::fromBase64(base64.toLatin1()));
    if (image.isNull()) {
        return QString();
    }
    const QString dir = Config::instance()->cacheDir() + QStringLiteral("/chat");
    QDir().mkpath(dir);
    const QString path = dir + QLatin1Char('/') +
                         QUuid::createUuid().toString(QUuid::WithoutBraces) +
                         QStringLiteral(".png");
    return image.save(path) ? path : QString();
}

void ChatBridge::pickWorkspace(int callId)
{
    QWindow *owner = QGuiApplication::focusWindow();
    auto *dialog = new QFileDialog(nullptr, tr("打开工作区文件夹"), QDir::homePath());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFileMode(QFileDialog::Directory);
    dialog->setOption(QFileDialog::ShowDirsOnly);
    dialog->winId();
    dialog->windowHandle()->setTransientParent(owner);
    connect(dialog, &QDialog::finished, this, [this, dialog, callId](int result) {
        const QString path = result == QDialog::Accepted
            ? QFileInfo(dialog->selectedFiles().value(0)).canonicalFilePath() : QString();
        replyTo(callId)(path, QString());
    });
    dialog->open();
}

void ChatBridge::pickAttachments(int callId, const QString &workspace)
{
    QWindow *owner = QGuiApplication::focusWindow();
    const QFileInfo folder(workspace);
    const QString directory = folder.isAbsolute() && folder.isDir() ? folder.absoluteFilePath() : QDir::homePath();
    QFileDialog dialog(nullptr, tr("选择附件"), directory);
    dialog.setFileMode(QFileDialog::ExistingFiles);
    dialog.winId();
    dialog.windowHandle()->setTransientParent(owner);
    const QStringList files = dialog.exec() == QDialog::Accepted ? dialog.selectedFiles() : QStringList();

    /* The page only needs a line per file: AI Core reads the path itself. */
    QJsonArray attachments;
    const QMimeDatabase mimeDatabase;
    for (const QString &file : files) {
        const QFileInfo info(file);
        const QMimeType mime = mimeDatabase.mimeTypeForFile(info);
        attachments.append(QJsonObject{
            { QStringLiteral("path"), info.absoluteFilePath() },
            { QStringLiteral("name"), info.fileName() },
            { QStringLiteral("image"), mime.name().startsWith(QLatin1String("image/")) },
        });
    }
    replyTo(callId)(attachments, QString());
}

void ChatBridge::fetchAccountModels(int callId, const QString &accountId,
                                    const QString &baseUrl, const QString &protocol,
                                    const QString &apiKey)
{
    QJsonObject params;
    if (!accountId.isEmpty()) {
        params.insert(QStringLiteral("accountId"), accountId);
    }
    if (!baseUrl.isEmpty()) {
        params.insert(QStringLiteral("baseUrl"), baseUrl);
    }
    if (!protocol.isEmpty()) {
        params.insert(QStringLiteral("protocol"), protocol);
    }
    if (!apiKey.isEmpty()) {
        params.insert(QStringLiteral("apiKey"), apiKey);
    }
    AiCore::instance()->call(QStringLiteral("gxde-ai-core/auth/providers/models"), params,
                             replyTo(callId));
}

qint64 ChatBridge::attachmentSize(const QString &path) const
{
    const QFileInfo file(path);
    return file.isFile() ? file.size() : -1;
}

QString ChatBridge::attachmentPreview(const QString &path) const
{
    return attachmentImage(path, 160, 120);
}

QString ChatBridge::attachmentImage(const QString &path, int maxWidth, int maxHeight) const
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        return {};
    }
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > maxWidth || size.height() > maxHeight) {
        reader.setScaledSize(size.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio));
    }
    const QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

void ChatBridge::revealTurn()
{
    const QString id = m_running.contains(m_revealConversation) ? m_revealConversation
                      : m_running.isEmpty() ? QString() : *m_running.constBegin();
    if (!id.isEmpty()) Q_EMIT turnRevealRequested(id);
}

AiCore::Callback ChatBridge::replyTo(int callId)
{
    return [self = QPointer<ChatBridge>(this), callId](const QJsonValue &result,
                                                       const QString &error) {
        if (self) {
            Q_EMIT self->replied(callId, result.toVariant(),
                                 error.isEmpty() ? QString() : AiCore::friendlyError(error));
        }
    };
}

void ChatBridge::endTurn(const QString &conversationId, const QString &stopReason)
{
    if (!m_running.remove(conversationId)) return;
    Q_EMIT finished(conversationId, stopReason);
    Q_EMIT busyChanged();
}

void ChatBridge::pageReset()
{
    m_pageReady = false;
}
