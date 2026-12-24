// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#include "chatclient.h"

#include <QRegularExpression>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUuid>

#include <QJsonArray>
#include <QJsonDocument>

#include <utility>

#include "chatattachments.h"
#include "memorycontext.h"
#include "config.h"

namespace {

constexpr char kProviderMethod[] = "hachimi-provider-account";

// Amount of messages that a rebuilt session see.
constexpr int kReplayMessages = 40;
constexpr int kReplayChars = 24000;

QString speaker(const ChatMessage &message)
{
    if (message.role == QStringLiteral("user")) {
        return QObject::tr("用户");
    }

    if (message.role == QStringLiteral("assistant")) {
        return QObject::tr("小埃");
    }

    return QObject::tr("备注");
}


QString sessionContext(const QVector<ChatMessage> &earlier)
{
    QString context = QObject::tr(
        "你是 GXDE 桌面上的助手「小埃同学」，正在通过图形界面的对话窗口与用户交流（不是终端）。"
        "请使用用户的语言回答，可以使用 Markdown。");

    const QString systemPrompt =
        Config::instance()->get(QStringLiteral("chat/systemPrompt")).toString().trimmed();
    if (!systemPrompt.isEmpty()) {
        context += QStringLiteral("\n\n") + QObject::tr("用户的额外要求：") +
                   QLatin1Char('\n') + systemPrompt;
    }

    QStringList lines;
    int chars = 0;
    for (int i = earlier.size() - 1; i >= 0 && lines.size() < kReplayMessages; --i) {
        const ChatMessage &message = earlier.at(i);
        const QString content = message.content.trimmed();
        if (content.isEmpty() || content.startsWith(QStringLiteral("⚠️"))) {
            continue;
        }

        const QString line = speaker(message) + QStringLiteral("：") + content;
        if (chars + line.size() > kReplayChars && !lines.isEmpty()) {
            break;
        }

        chars += line.size();
        lines.prepend(line.left(kReplayChars));
    }
    if (!lines.isEmpty()) {
        context += QStringLiteral("\n\n") +
                   QObject::tr("以下是这段对话此前的记录（可能已截断），请在此基础上继续：") +
                   QStringLiteral("\n\n") + lines.join(QStringLiteral("\n\n"));
    }
    
    return context + QStringLiteral("\n\n---\n") + QObject::tr("用户的新消息：") +
           QLatin1Char('\n');
}

/** Whether a session is still usable after \a error; a history the provider refuses would fail forever. */
bool keepsSession(const QString &error)
{
    static const QRegularExpression lost(
        QStringLiteral("HTTP 4(00|13|22)\\b|context window|Session not found"),
        QRegularExpression::CaseInsensitiveOption);
    return !lost.match(error).hasMatch();
}

}

QStringList ChatClient::modeIds()
{
    return { QStringLiteral("default"), QStringLiteral("autoEdit"), QStringLiteral("yolo"),
             QStringLiteral("plan") };
}

QString ChatClient::modeLabel(const QString &modeId)
{
    if (modeId == QStringLiteral("autoEdit")) {
        return tr("自动允许编辑");
    }

    if (modeId == QStringLiteral("yolo")) {
        return tr("全部自动允许");
    }

    if (modeId == QStringLiteral("plan")) {
        return tr("规划");
    }

    return tr("每次确认");
}

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
{
    m_mode = Config::instance()
                 ->get(QStringLiteral("chat/approvalMode"), QStringLiteral("default"))
                 .toString();
    if (!modeIds().contains(m_mode)) {
        m_mode = QStringLiteral("default");
    }

    AiCore *core = AiCore::instance();
    connect(core, &AiCore::sessionUpdate, this, &ChatClient::handleUpdate);
    connect(core, &AiCore::permissionRequested, this, &ChatClient::handlePermission);
    connect(core, &AiCore::accountsChanged, this, [this]() { m_sessions.clear(); });
    connect(core, &AiCore::stopped, this, [this](const QString &reason) {
        m_sessions.clear();
        if (busy()) {
            m_permissions.clear();
            endTurn();
            Q_EMIT failed(reason);
        }
    });
}

ChatClient::~ChatClient()
{
    cancel();
}

void ChatClient::send(const QString &conversationId, const QVector<ChatMessage> &history,
                      const ChatProvider &provider, const QString &workspace, bool code)
{
    cancel();
    m_turnCode = code && !workspace.isEmpty();
    if (history.isEmpty() || history.constLast().role != QStringLiteral("user")) {
        Q_EMIT failed(tr("没有要发送的消息"));
        return;
    }
    const QFileInfo folder(workspace);
    if (!workspace.isEmpty() && (!folder.isAbsolute() || !folder.isDir())) {
        Q_EMIT failed(tr("工作区文件夹不可用：%1").arg(workspace));
        return;
    }
    startTurn(conversationId, history, provider, workspace);
}

void ChatClient::retry(const QString &conversationId, int messageCount)
{
    if (busy()) return;
    const auto it = m_sessions.constFind(conversationId);
    if (it == m_sessions.constEnd() || it->synced != messageCount) {
        Q_EMIT failed(tr("中断的会话已不可用，无法就地重试。"));
        return;
    }
    m_turnConversation = conversationId;
    m_turnEffort = it->provider.effort;
    m_turnCode = it->code;
    ++m_turnToken;
    m_turnWorkspace = it->workspace;
    m_turnMemoryProgram = it->memoryProgram;
    m_turnMemoryRevision = MemoryContext::revision();
    const QString sessionId = it->id;
    const int token = m_turnToken;
    m_memoryProcess = MemoryContext::prepare(this, m_turnMemoryProgram, m_turnWorkspace, it->memoryRevision != m_turnMemoryRevision,
        [=, this](const QString &context) {
            if (token != m_turnToken) return;
            m_memoryProcess.clear();
            m_turnMemoryContext = context;
            prompt(conversationId, sessionId, {}, messageCount, true);
        });
}

void ChatClient::startTurn(const QString &conversationId, const QVector<ChatMessage> &history,
                           const ChatProvider &provider, const QString &workspace)
{
    m_turnConversation = conversationId;
    m_turnEffort = provider.effort;
    m_turnSession.clear();
    const int token = ++m_turnToken;
    m_turnWorkspace = m_turnCode ? workspace : QString();
    m_turnMemoryProgram = MemoryContext::program();
    m_turnMemoryRevision = MemoryContext::revision();
    const auto current = m_sessions.constFind(conversationId);
    const bool snapshot = current == m_sessions.constEnd() || current->synced != history.size() - 1 ||
        current->workspace != m_turnWorkspace || current->memoryProgram != m_turnMemoryProgram ||
        current->memoryRevision != m_turnMemoryRevision;
    m_memoryProcess = MemoryContext::prepare(this, m_turnMemoryProgram, m_turnWorkspace, snapshot,
        [=, this](const QString &context) {
            if (token != m_turnToken) return;
            m_memoryProcess.clear();
            m_turnMemoryContext = context;
            if (context.isEmpty()) m_turnMemoryProgram.clear();
            const auto current = m_sessions.constFind(conversationId);
            if (current != m_sessions.constEnd() &&
                (current->workspace != m_turnWorkspace || current->memoryProgram != m_turnMemoryProgram)) {
                m_sessions.remove(conversationId);
            }
            startPreparedTurn(conversationId, history, provider, workspace);
        });
}

void ChatClient::startPreparedTurn(const QString &conversationId, const QVector<ChatMessage> &history,
                                   const ChatProvider &provider, const QString &workspace)
{
    const int token = m_turnToken;
    const int earlier = history.size() - 1;
    QStringList attachments;
    const QString text = ChatAttachments::takeLines(history.constLast().content, &attachments);
    const int syncedAfter = history.size() + 1;

    const auto it = m_sessions.constFind(conversationId);
    if (it != m_sessions.constEnd() && it->synced == earlier) {
        const QString sessionId = it->id;
        useProvider(conversationId, sessionId, provider, [=, this]() {
            prompt(conversationId, sessionId, ChatAttachments::promptBlocks(QString(), text, attachments),
                   syncedAfter);
        });
        return;
    }
    m_sessions.remove(conversationId);

    const QJsonArray blocks = ChatAttachments::promptBlocks(sessionContext(history.mid(0, earlier)), text,
                                           attachments);
    AiCore *core = AiCore::instance();

    auto fail = [this, token](const QString &error) {
        if (token != m_turnToken) {
            return;
        }
        endTurn();
        Q_EMIT failed(AiCore::friendlyError(error));
    };

    core->call(
        QStringLiteral("authenticate"),
        { { QStringLiteral("methodId"), QString::fromLatin1(kProviderMethod) } },
        [=, this](const QJsonValue &, const QString &authError) {
            if (token != m_turnToken) {
                return;
            }
            if (!authError.isEmpty()) {
                fail(authError);
                return;
            }
            core->call(
                QStringLiteral("session/new"),
                { { QStringLiteral("cwd"), workspace.isEmpty() ? AiCore::workspace() : workspace },
                  { QStringLiteral("mcpServers"), mcpServers() } },
                [=, this](const QJsonValue &result, const QString &error) {
                    if (token != m_turnToken) {
                        return;
                    }
                    const QString sessionId =
                        result.toObject().value(QStringLiteral("sessionId")).toString();
                    if (!error.isEmpty() || sessionId.isEmpty()) {
                        fail(error.isEmpty() ? tr("GXDE AI Core 没有创建会话") : error);
                        return;
                    }
                    Session session{ sessionId, 0, m_turnCode };
                    session.workspace = m_turnWorkspace;
                    session.memoryProgram = m_turnMemoryProgram;
                    session.memoryAuthorModel = result.toObject().value("models").toObject().value("currentModelId").toString();
                    m_sessions.insert(conversationId, session);
                    const QString current = result.toObject()
                                                .value(QStringLiteral("modes"))
                                                .toObject()
                                                .value(QStringLiteral("currentModeId"))
                                                .toString();
                    const auto begin = [=, this]() {
                        useProvider(conversationId, sessionId, provider, [=, this]() {
                            prompt(conversationId, sessionId, blocks, syncedAfter);
                        });
                    };
                    if (current == m_mode) {
                        begin();
                        return;
                    }
                    core->call(QStringLiteral("session/set_mode"),
                               { { QStringLiteral("sessionId"), sessionId },
                                 { QStringLiteral("modeId"), m_mode } },
                               [=, this](const QJsonValue &, const QString &modeError) {
                                   if (token != m_turnToken) return;
                                   if (!modeError.isEmpty()) {
                                       m_sessions.remove(conversationId);
                                       fail(modeError);
                                       return;
                                   }
                                   begin();
                               });
                });
        });
}

void ChatClient::useProvider(const QString &conversationId, const QString &sessionId,
                             const ChatProvider &provider, const std::function<void()> &then)
{
    const int token = m_turnToken;
    const auto applyEffort = [=, this]() {
        auto session = m_sessions.find(conversationId);
        if (session != m_sessions.end() && session->id == sessionId) {
            session->desiredEffort = m_turnEffort;
            session->afterEffort = then;
            syncEffort(conversationId);
        }
    };
    const auto it = m_sessions.constFind(conversationId);
    if (provider.accountId.isEmpty() || it == m_sessions.constEnd() ||
        (it->provider.accountId == provider.accountId &&
         (provider.model.isEmpty() || it->provider.model == provider.model))) {
        applyEffort();
        return;
    }

    /* new sessions start on the default account */
    QJsonObject params{ { QStringLiteral("sessionId"), sessionId } };
    QString method;
    if (it->provider.accountId == provider.accountId) {
        method = QStringLiteral("gxde-ai-core/session/setModel");
        params.insert(QStringLiteral("modelId"), provider.model);
    } else {
        method = QStringLiteral("gxde-ai-core/session/setProvider");
        params.insert(QStringLiteral("providerAccountId"), provider.accountId);
        if (!provider.model.isEmpty()) {
            params.insert(QStringLiteral("model"), provider.model);
        }
    }

    AiCore::instance()->call(method, params,
                             [=, this](const QJsonValue &result, const QString &error) {
                                 if (token != m_turnToken) {
                                     return;
                                 }
                                 if (!error.isEmpty()) {
                                     m_sessions.remove(conversationId);
                                     endTurn();
                                     Q_EMIT failed(AiCore::friendlyError(error));
                                     return;
                                 }
                                 auto session = m_sessions.find(conversationId);
                                 if (session != m_sessions.end() && session->id == sessionId) {
                                     session->provider = provider;
                                     session->memoryAuthorModel = result.toObject().value("model").toString(
                                         result.toObject().value("modelId").toString(provider.model));
                                 }
                                 applyEffort();
                             });
}

void ChatClient::setEffort(const QString &conversationId, const QString &effort)
{
    if (conversationId == m_turnConversation) {
        m_turnEffort = effort;
    }
    auto session = m_sessions.find(conversationId);
    if (session != m_sessions.end()) {
        session->desiredEffort = effort;
        syncEffort(conversationId);
    }
}

void ChatClient::syncEffort(const QString &conversationId)
{
    auto session = m_sessions.find(conversationId);
    if (session == m_sessions.end() || session->updatingEffort) {
        return;
    }
    const QString effort = session->desiredEffort;
    if (session->appliedEffort == effort) {
        if (auto ready = std::exchange(session->afterEffort, {})) {
            ready();
        }
        return;
    }

    session->updatingEffort = true;
    const QString sessionId = session->id;
    AiCore::instance()->call(
        QStringLiteral("gxde-ai-core/session/setReasoningEffort"),
        { { QStringLiteral("sessionId"), sessionId },
          { QStringLiteral("effort"), effort.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(effort) } },
        [=, this](const QJsonValue &, const QString &error) {
            auto current = m_sessions.find(conversationId);
            if (current == m_sessions.end() || current->id != sessionId) {
                return;
            }
            current->updatingEffort = false;
            if (error.isEmpty()) {
                current->appliedEffort = effort;
            } else if (current->desiredEffort == effort) {
                if (current->afterEffort) {
                    m_sessions.erase(current);
                    endTurn();
                    Q_EMIT failed(AiCore::friendlyError(error));
                } else {
                    Q_EMIT settingFailed(tr("推理强度切换失败：%1").arg(AiCore::friendlyError(error)));
                }
                return;
            }
            syncEffort(conversationId);
        });
}

void ChatClient::prompt(const QString &conversationId, const QString &sessionId,
                        const QJsonArray &blocks, int syncedAfter, bool retry)
{
    const int token = m_turnToken;
    m_turnSession = sessionId;
    m_turnSynced = syncedAfter;
    QJsonObject params{ { QStringLiteral("sessionId"), sessionId }, { QStringLiteral("prompt"), blocks } };
    QJsonObject meta;
    if (retry) meta.insert(QStringLiteral("gxde-ai-core/retry"), true);
    if (m_turnCode) meta.insert(QStringLiteral("gxde-ai-core/history"), QJsonObject{
        { QStringLiteral("conversationId"), conversationId },
        { QStringLiteral("messageIndex"), syncedAfter - 2 }
    });
    if (!m_turnMemoryContext.isEmpty()) {
        QString context = m_turnMemoryContext;
        const auto session = m_sessions.constFind(conversationId);
        if (session != m_sessions.constEnd() && !session->memoryAuthorModel.isEmpty()) {
            context += "\nCurrent selected model for created_by (JSON array): " +
                QString::fromUtf8(QJsonDocument(QJsonArray{session->memoryAuthorModel}).toJson(QJsonDocument::Compact));
        }
        meta.insert(QStringLiteral("gxde-ai-core/context_injector"),
                    QJsonObject{ { QStringLiteral("text"), context } });
    }
    if (!meta.isEmpty()) params.insert(QStringLiteral("_meta"), meta);
    AiCore::instance()->call(
        QStringLiteral("session/prompt"), params,
        [=, this](const QJsonValue &result, const QString &error) {
            if (token != m_turnToken) {
                return;
            }
            dropPermissions();
            endTurn();
            if (!error.isEmpty()) {
                const bool interrupted = error.trimmed() == QStringLiteral("terminated") ||
                    error.contains(QStringLiteral("Provider stream ended before a completion marker"));
                auto it = m_sessions.find(conversationId);
                const bool resumable = interrupted ||
                    (AiCore::instance()->resumesInterrupted() && keepsSession(error));
                if (resumable && it != m_sessions.end() && it->id == sessionId) {
                    // Keep completed tool rounds available when the user sends “continue”.
                    it->synced = syncedAfter;
                } else {
                    m_sessions.remove(conversationId);
                }
                Q_EMIT failed(AiCore::friendlyError(error));
                return;
            }

            const QString stopReason =
                result.toObject().value(QStringLiteral("stopReason")).toString();
            auto it = m_sessions.find(conversationId);
            if (it != m_sessions.end() && it->id == sessionId) {
                if (stopReason == QStringLiteral("cancelled") && !AiCore::instance()->resumesInterrupted()) {
                    m_sessions.erase(it);
                } else {
                    it->synced = syncedAfter;
                    it->memoryRevision = m_turnMemoryRevision;
                }
            }

            Q_EMIT finished(stopReason);
        });
}

void ChatClient::cancel()
{
    if (m_memoryProcess) {
        m_memoryProcess->disconnect();
        m_memoryProcess->kill();
        m_memoryProcess->deleteLater();
        m_memoryProcess.clear();
    }
    if (!busy()) {
        return;
    }

    if (!m_turnSession.isEmpty()) {
        AiCore::instance()->notify(QStringLiteral("session/cancel"),
                                   { { QStringLiteral("sessionId"), m_turnSession } });
    }

    dropPermissions();
    /* AI Core keeps the finished tool rounds of a cancelled turn, so the next message can go on from there */
    const auto session = m_sessions.find(m_turnConversation);
    if (session != m_sessions.end()) {
        if (!m_turnSession.isEmpty() && session->id == m_turnSession && AiCore::instance()->resumesInterrupted()) {
            session->synced = m_turnSynced;
        } else {
            m_sessions.erase(session);
        }
    }
    endTurn();
}

void ChatClient::endTurn()
{
    ++m_turnToken;
    m_turnConversation.clear();
    m_turnSession.clear();
}

void ChatClient::forget(const QString &conversationId)
{
    if (m_turnConversation == conversationId) {
        cancel();
    }
    m_sessions.remove(conversationId);
}

void ChatClient::resetSessions()
{
    m_sessions.clear();
}

void ChatClient::setMode(const QString &modeId)
{
    if (!modeIds().contains(modeId) || modeId == m_mode) {
        return;
    }

    m_mode = modeId;
    Config::instance()->set(QStringLiteral("chat/approvalMode"), modeId);
    Config::instance()->sync();
    QStringList sessionIds;
    for (const Session &session : std::as_const(m_sessions)) {
        sessionIds.append(session.id);
    }
    /* an account change forgets the sessions, the running turn still uses its own */
    if (!m_turnSession.isEmpty() && !sessionIds.contains(m_turnSession)) {
        sessionIds.append(m_turnSession);
    }
    for (const QString &sessionId : std::as_const(sessionIds)) {
        AiCore::instance()->call(QStringLiteral("session/set_mode"),
                                 { { QStringLiteral("sessionId"), sessionId },
                                   { QStringLiteral("modeId"), modeId } },
                                 [this, sessionId, modeId](const QJsonValue &, const QString &error) {
                                     if (m_mode != modeId) {
                                         return;
                                     }
                                     if (!error.isEmpty()) {
                                         Q_EMIT settingFailed(tr("权限模式切换失败：%1").arg(AiCore::friendlyError(error)));
                                         return;
                                     }
                                     if (modeId == QStringLiteral("yolo")) {
                                         allowPending(sessionId);
                                     }
                                 });
    }
}

void ChatClient::allowPending(const QString &sessionId)
{
    const QHash<QString, AiCorePermission> pending = m_permissions;
    for (auto it = pending.constBegin(); it != pending.constEnd(); ++it) {
        /* questions want the user's own answer in every mode */
        if (it->sessionId != sessionId || !it->questions.isEmpty()) {
            continue;
        }
        QString allow;
        bool always = false;
        for (const QJsonObject &option : it->options) {
            const QString kind = option.value(QStringLiteral("kind")).toString();
            if (kind == QStringLiteral("allow_once") && allow.isEmpty()) {
                allow = option.value(QStringLiteral("optionId")).toString();
            }
            always = always || kind == QStringLiteral("allow_always");
        }
        /* approving a plan is a decision too: it comes as "other" and cannot be allowed for good */
        const bool plan = !always &&
            it->toolCall.value(QStringLiteral("kind")).toString() == QStringLiteral("other");
        if (allow.isEmpty() || plan) {
            continue;
        }
        answerPermission(it.key(), allow);
        Q_EMIT permissionDropped(it.key());
    }
}

void ChatClient::answerPermission(const QString &key, const QString &optionId, const QJsonObject &answers)
{
    if (!m_permissions.contains(key)) {
        return;
    }
    const AiCorePermission request = m_permissions.take(key);
    QString chosen = optionId;
    if (chosen.isEmpty()) {
        for (const QJsonObject &option : request.options) {
            if (option.value(QStringLiteral("kind")).toString() ==
                QStringLiteral("reject_once")) {
                chosen = option.value(QStringLiteral("optionId")).toString();
                break;
            }
        }
    }
    AiCore::instance()->answerPermission(request.rpcId, chosen, answers);
}

void ChatClient::dropPermissions()
{
    const QHash<QString, AiCorePermission> pending = m_permissions;
    m_permissions.clear();
    for (auto it = pending.constBegin(); it != pending.constEnd(); ++it) {
        AiCore::instance()->answerPermission(it->rpcId, QString());
        Q_EMIT permissionDropped(it.key());
    }
}

void ChatClient::handleUpdate(const QString &sessionId, const QJsonObject &update)
{
    if (!busy() || sessionId != m_turnSession) {
        return;
    }
    const QString kind = update.value(QStringLiteral("sessionUpdate")).toString();
    if (kind != QStringLiteral("available_commands_update")) {
        Q_EMIT activity();
    }
    const QJsonObject stream = update.value(QStringLiteral("_meta")).toObject()
                                   .value(QStringLiteral("gxde-ai-core/stream")).toObject();
    const QString phase = stream.value(QStringLiteral("phase")).toString();
    const QString streamId = stream.value(QStringLiteral("id")).toString();
    if (!streamId.isEmpty() && (phase == QStringLiteral("start") || phase == QStringLiteral("retry"))) {
        Q_EMIT streamState(streamId, phase);
    }
    if (kind == QStringLiteral("plan")) {
        Q_EMIT plan(update.value(QStringLiteral("entries")).toArray());
    } else if (kind == QStringLiteral("usage_update")) {
        const qint64 used = update.value(QStringLiteral("used")).toInteger(-1);
        const qint64 size = update.value(QStringLiteral("size")).toInteger(-1);
        QJsonObject cost = update.value(QStringLiteral("cost")).toObject();
        if (!cost.isEmpty()) {
            cost.insert(QStringLiteral("scope"), QStringLiteral("session"));
        } else {
            cost = update.value(QStringLiteral("_meta")).toObject()
                       .value(QStringLiteral("gxde-ai-core/requestCost")).toObject();
            if (!cost.isEmpty())
                cost.insert(QStringLiteral("scope"), QStringLiteral("request"));
        }
        const QJsonObject billing = update.value(QStringLiteral("_meta")).toObject()
                                        .value(QStringLiteral("gxde-ai-core/billing")).toObject();
        if (!billing.isEmpty())
            cost.insert(QStringLiteral("billing"), billing);
        if ((used >= 0 && size > 0) || !cost.isEmpty())
            Q_EMIT contextUsage(used, size, cost);
    } else if (kind == QStringLiteral("agent_message_chunk")) {
        const QJsonObject content = update.value(QStringLiteral("content")).toObject();
        if (content.value(QStringLiteral("type")).toString() == QStringLiteral("text")) {
            const QString text = content.value(QStringLiteral("text")).toString();
            /* set_mode echoes the new mode into the message stream */
            if (!text.isEmpty() && !text.startsWith(QStringLiteral("[MODE_UPDATE]"))) {
                Q_EMIT delta(text);
            }
        }
    } else if (kind == QStringLiteral("agent_thought_chunk")) {
        const QJsonObject content = update.value(QStringLiteral("content")).toObject();
        const QString text = content.value(QStringLiteral("text")).toString();
        if (content.value(QStringLiteral("type")).toString() == QStringLiteral("text") &&
                !text.isEmpty()) {
            Q_EMIT thought(text);
        }
    } else if (kind == QStringLiteral("tool_call") ||
               kind == QStringLiteral("tool_call_update")) {
        Q_EMIT toolCall(update.value(QStringLiteral("toolCallId")).toString(),
                        update.value(QStringLiteral("title")).toString(),
                        update.value(QStringLiteral("kind")).toString(),
                        update.value(QStringLiteral("status")).toString(),
                        update.contains(QStringLiteral("content"))
                                ? update.value(QStringLiteral("content"))
                                : QJsonValue(QJsonValue::Null),
                        update.value(QStringLiteral("rawInput")));
    }
}

void ChatClient::handlePermission(const AiCorePermission &request)
{
    if (request.sessionId != m_turnSession) return;
    if (!busy()) {
        AiCore::instance()->answerPermission(request.rpcId, QString());
        return;
    }
    const QString key = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_permissions.insert(key, request);
    Q_EMIT permissionRequested(key, request);
}

QJsonArray ChatClient::mcpServers() const
{
    QJsonArray servers;
    const QString controller = QStandardPaths::findExecutable(QStringLiteral("gxde-ai-controller"));
    if (!controller.isEmpty()) {
        servers.append(QJsonObject{ { QStringLiteral("name"), QStringLiteral("gxde_system") },
                                    { QStringLiteral("command"), controller },
                                    { QStringLiteral("args"), QJsonArray{ QStringLiteral("mcp") } },
                                    { QStringLiteral("env"), QJsonArray{} } });
    }
    if (!m_turnMemoryProgram.isEmpty()) {
        servers.append(MemoryContext::server(m_turnMemoryProgram, m_turnWorkspace));
    }
    const QString json =
        Config::instance()->get(QStringLiteral("chat/mcpServers")).toString().trimmed();
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    for (const QJsonValue &value : document.array()) {
        const QJsonObject object = value.toObject();
        const QString command = object.value(QStringLiteral("command")).toString();
        if (command.isEmpty()) {
            continue;
        }
        QString name = object.value(QStringLiteral("name")).toString();
        if (name.isEmpty()) {
            name = QStringLiteral("mcp%1").arg(servers.size() + 1);
        }
        if (name == QStringLiteral("gxde_memory")) continue; // Reserved built-in server.
        QJsonArray args;
        for (const QJsonValue &arg : object.value(QStringLiteral("args")).toArray()) {
            args.append(arg.toString());
        }
        QJsonArray env;
        const QJsonObject envObject = object.value(QStringLiteral("env")).toObject();
        for (auto it = envObject.constBegin(); it != envObject.constEnd(); ++it) {
            env.append(QJsonObject{ { QStringLiteral("name"), it.key() },
                                    { QStringLiteral("value"), it.value().toString() } });
        }
        servers.append(QJsonObject{ { QStringLiteral("name"), name },
                                    { QStringLiteral("command"), command },
                                    { QStringLiteral("args"), args },
                                    { QStringLiteral("env"), env } });
    }
    return servers;
}
