// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QVector>

#include <functional>

#include "aicore.h"

struct ChatMessage
{
    QString role; // system / user / assistant
    QString content;
};

/** An AI Core provider account and model; empty means the account set as default. */
struct ChatProvider
{
    QString accountId;
    QString model;
    QString effort;
};

/**
 * Runs the chat turns of the conversations on GXDE AI Core.
 *
 * Every conversation gets its own AI Core session, which keeps the history,
 * compresses it and runs the tools.  The conversation list stays the source
 * of truth: when it no longer matches what the session saw (a message was
 * edited, a successful answer regenerated, the agent restarted …) the next turn starts a
 * fresh session and hands it the earlier messages as context.
 */
class ChatClient : public QObject
{
    Q_OBJECT

public:
    /** ACP session modes, in the order the UI offers them. */
    static QStringList modeIds();
    static QString modeLabel(const QString &modeId);

    explicit ChatClient(QObject *parent = nullptr);
    ~ChatClient() override;

    bool busy() const { return !m_turnConversation.isEmpty(); }

    /**
     * Answer the last message of \a history, which must be the user's.
     * \a conversationId ties the turn to its AI Core session.
     */
    void send(const QString &conversationId, const QVector<ChatMessage> &history,
              const ChatProvider &provider, const QString &workspace = {}, bool code = false);
    void retry(const QString &conversationId, int messageCount);
    void cancel();

    /** Drop the session of a conversation that was deleted. */
    void forget(const QString &conversationId);
    /** Start every conversation on a fresh session next time (settings changed). */
    void resetSessions();

    QString mode() const { return m_mode; }
    /** Applies to the running sessions and every new one. */
    void setMode(const QString &modeId);

    /** Answer a pending permission request; empty \a optionId rejects. */
    void setEffort(const QString &conversationId, const QString &effort);
    void answerPermission(const QString &key, const QString &optionId, const QJsonObject &answers = {});

signals:
    void plan(const QJsonArray &entries);
    void delta(const QString &text);
    void settingFailed(const QString &error);
    void contextUsage(qint64 used, qint64 size, const QJsonObject &cost);
    void thought(const QString &text);
    void streamState(const QString &id, const QString &phase);
    /**
     * A tool started, progressed or ended (\a status: pending, in_progress, completed, failed).
     * \a content is the ACP ToolCallContent array, or null when this update left it unchanged.
     */
    void toolCall(const QString &toolCallId, const QString &title, const QString &kind,
                  const QString &status, const QJsonValue &content, const QJsonValue &rawInput);
    /** \a key identifies the request for answerPermission(). */
    void permissionRequested(const QString &key, const AiCorePermission &request);
    /** The request was settled without the user (cancelled turn, switch to yolo). */
    void permissionDropped(const QString &key);
    void finished(const QString &stopReason);
    void failed(const QString &error);
    /**
     * The running turn's session reported something (text, thoughts, tools,
     * usage).  AI Core retries failed model requests for minutes without a
     * word, so a long silence is worth telling the user about.
     */
    void activity();

private:
    struct Session
    {
        QString id;
        /* conversation messages the session has seen */
        int synced = 0;
        bool code = false;
        QString workspace;
        QString memoryProgram;
        quint64 memoryRevision = 0;
        QString memoryAuthorModel;
        ChatProvider provider;
        QString appliedEffort;
        QString desiredEffort;
        bool updatingEffort = false;
        std::function<void()> afterEffort;
    };

    void startTurn(const QString &conversationId, const QVector<ChatMessage> &history,
                   const ChatProvider &provider, const QString &workspace);
    void startPreparedTurn(const QString &conversationId, const QVector<ChatMessage> &history,
                           const ChatProvider &provider, const QString &workspace);
    /** Switch the session to \a provider if it is on another, then run \a then. */
    void useProvider(const QString &conversationId, const QString &sessionId,
                     const ChatProvider &provider, const std::function<void()> &then);
    void syncEffort(const QString &conversationId);
    void prompt(const QString &conversationId, const QString &sessionId,
                const QJsonArray &blocks, int syncedAfter, bool retry = false);
    void endTurn();
    void dropPermissions();
    /** Approve what \a sessionId asked before it switched to yolo; AI Core does not ask again. */
    void allowPending(const QString &sessionId);
    void handleUpdate(const QString &sessionId, const QJsonObject &update);
    void handlePermission(const AiCorePermission &request);
    QJsonArray mcpServers() const;

    QString m_mode;
    QHash<QString, Session> m_sessions; // by conversation id

    /* the running turn */
    QString m_turnConversation;
    QString m_turnSession;
    int m_turnSynced = 0; // messages the session has seen once this turn is over
    QString m_turnEffort;
    int m_turnToken = 0;
    bool m_turnCode = false;
    QString m_turnMemoryProgram;
    quint64 m_turnMemoryRevision = 0;
    QString m_turnMemoryContext;
    QString m_turnWorkspace;
    QPointer<QProcess> m_memoryProcess;
    QHash<QString, AiCorePermission> m_permissions; // by key
};
