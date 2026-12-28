// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CHAT_BRIDGE_H
#define CHAT_BRIDGE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QHash>
#include <QSet>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

#include "aicore.h"

class ChatClient;
class ChatTitler;
class QWebEngineScript;

// This class is responsible for Web UI IPC (Qt backend <---> React Web frontend)
class ChatBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)

public:
    explicit ChatBridge(QObject *parent = nullptr);

    static QWebEngineScript bootstrapScript();
    Q_INVOKABLE void pageReset();
    Q_INVOKABLE void openWorkspaceDialog(int callId, bool deleting, const QString &path, const QString &name, int count)
    { Q_EMIT workspaceDialogRequested(callId, deleting, path, name, count); }
    Q_INVOKABLE void openSettings() { Q_EMIT settingsRequested(); }
    Q_INVOKABLE void openSkills(const QString &workspace, int sidebarWidth, bool animated)
    { Q_EMIT skillsRequested(workspace, sidebarWidth, animated); }
    Q_INVOKABLE void closePanel(bool animated) { Q_EMIT conversationRequested(animated); }
    Q_INVOKABLE void openMemory(int sidebarWidth, bool animated) { Q_EMIT memoryRequested(sidebarWidth, animated); }

    bool busy() const { return !m_running.isEmpty(); }
    QString mode() const;
    void setMode(const QString &modeId);
    void ask(const QString &text, const QStringList &files);
    Q_INVOKABLE void ready();
    Q_INVOKABLE QJsonArray modes() const;
    /** Empty \a providerAccountId answers with the default account. */
    Q_INVOKABLE void send(const QString &conversationId, const QJsonArray &history,
                          const QString &providerAccountId, const QString &model, const QString &effort, const QString &workspace, bool code = false);
    Q_INVOKABLE void summarizeTitle(int callId, const QString &question, const QString &answer,
                                    const QString &providerAccountId, const QString &model);
    Q_INVOKABLE void rewindHistory(int callId, const QString &conversationId, const QString &workspace, int messageIndex, bool files);
    Q_INVOKABLE void openHistoryDialog(int callId, bool code, int count)
    { Q_EMIT historyDialogRequested(callId, code, count); }
    Q_INVOKABLE void retry(const QString &conversationId, int messageCount);
    Q_INVOKABLE void cancel(const QString &conversationId);
    Q_INVOKABLE void forget(const QString &conversationId);
    Q_INVOKABLE void resetSessions();
    Q_INVOKABLE void setEffort(const QString &conversationId, const QString &effort);
    Q_INVOKABLE void answerPermission(const QString &key, const QString &optionId, const QJsonObject &answers);
    Q_INVOKABLE QJsonObject loadConversations() const;
    Q_INVOKABLE bool saveConversations(const QJsonObject &store);
    Q_INVOKABLE void listAccounts(int callId);
    Q_INVOKABLE void currentAccount(int callId);
    Q_INVOKABLE void accountBilling(int callId, const QString &accountId);
    Q_INVOKABLE void listSearchKeys(int callId);
    Q_INVOKABLE void skills(int callId, const QString &action, const QJsonObject &arguments);
    Q_INVOKABLE void pickSkillSource(int callId, bool directory);
    Q_INVOKABLE void updateSearchKey(int callId, const QString &provider, const QString &key);
    Q_INVOKABLE void saveAccount(int callId, const QJsonObject &account, const QString &apiKey);
    Q_INVOKABLE void deleteAccount(int callId, const QString &id);
    Q_INVOKABLE void activateAccount(int callId, const QString &id, const QString &model);
    /** {mcpServers, systemPrompt, sendOnEnter, portalEnabled, restoreLastMode,
     *  lastMode, lastWorkspace}: the chat settings outside AI Core. */
    Q_INVOKABLE QJsonObject settings() const;
    /** Empty on success, otherwise why nothing was saved. */
    Q_INVOKABLE QString saveSettings(const QJsonObject &settings);
    /** Remember the mode for the next start; called whenever it changes. */
    Q_INVOKABLE void saveUiState(const QString &mode, const QString &workspace);
    /** Whether \a path is a readable directory; drops a stale restored workspace. */
    Q_INVOKABLE bool workspaceExists(const QString &path) const;
    /** Store a dropped image (base64) for the model to read; returns its path. */
    Q_INVOKABLE QString saveImage(const QString &base64);
    /** 附件缩略图（data URL），非图片或读不出来返回空。 */
    Q_INVOKABLE qint64 attachmentSize(const QString &path) const;
    Q_INVOKABLE QString attachmentPreview(const QString &path) const;
    /** 同上，按给定像素上限等比缩小（不放大）。 */
    Q_INVOKABLE QString attachmentImage(const QString &path, int maxWidth, int maxHeight) const;
    /** 让 AI Core 按账号（或表单里的地址/协议/密钥）从上游拉取模型列表。 */
    Q_INVOKABLE void fetchAccountModels(int callId, const QString &accountId,
                                        const QString &baseUrl = QString(),
                                        const QString &protocol = QString(),
                                        const QString &apiKey = QString());
    /** Let the user pick local files; answers with [{path, name, image}]. */
    Q_INVOKABLE void pickWorkspace(int callId);
    Q_INVOKABLE void pickAttachments(int callId, const QString &workspace);

    /** Bring the conversation of the running turn into view. */
    void revealTurn();
    /** Stop AI Core; the next request starts it again. */
    Q_INVOKABLE void restartCore();

signals:
    void historyDialogRequested(int callId, bool code, int count);
    void settingsRequested();
    void skillsRequested(const QString &workspace, int sidebarWidth, bool animated);
    void conversationRequested(bool animated);
    void memoryRequested(int sidebarWidth, bool animated);
    void workspaceDialogRequested(int callId, bool deleting, const QString &path, const QString &name, int count);
    void busyChanged();
    void modeChanged();

    void plan(const QString &conversationId, const QJsonArray &entries);
    void delta(const QString &conversationId, const QString &text);
    void settingFailed(const QString &error);
    void contextUsage(const QString &conversationId, qint64 used, qint64 size, const QJsonObject &cost);
    void thought(const QString &conversationId, const QString &text);
    /** \a status: pending, in_progress, completed, failed; \a content: ACP content or null */
    void toolCall(const QString &conversationId, const QString &toolCallId, const QString &title,
                  const QString &kind, const QString &status, const QJsonValue &content, const QJsonValue &rawInput);

    void permissionRequested(const QString &conversationId, const QString &key,
                             const QJsonObject &toolCall, const QJsonArray &options, const QJsonArray &questions);
    void permissionDropped(const QString &key);
    void finished(const QString &conversationId, const QString &stopReason);
    void failed(const QString &conversationId, const QString &error);
    void activity(const QString &conversationId);
    void streamState(const QString &conversationId, const QString &id, const QString &phase);

    void accountsChanged();
    void askRequested(const QString &text, const QStringList &files);
    /* QWebChannel sends a QJsonValue argument as {}, a QVariant as JSON */
    void replied(int callId, const QVariant &result, const QString &error);

    void permissionPending(const QString &title);
    void coreRestarted();
    void turnRevealRequested(const QString &conversationId);
    /** URLs dropped at (x, y) in page coordinates; local files are file:// URLs. */
    void urlsDropped(const QStringList &urls, double x, double y);

private:
    AiCore::Callback replyTo(int callId);
    void endTurn(const QString &conversationId, const QString &stopReason);
    ChatClient *clientFor(const QString &conversationId);
    void cancelAll();

    QHash<QString, ChatClient *> m_clients;
    QSet<QString> m_running;
    QHash<QString, QString> m_permissionOwners;
    QString m_mode;
    ChatTitler *m_titler = nullptr;
    QString m_revealConversation;
    QString m_storePath;
    bool m_pageReady = false;
    QList<QPair<QString, QStringList>> m_pendingAsks;
};

#endif  /* CHAT_BRIDGE_H */
