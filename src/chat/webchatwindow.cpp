// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#include "webchatwindow.h"
#include "gxdeskill.h"

#include "config.h"
#include "aicoreaccounts.h"
#include "chatbridge.h"
#include "memorymanager.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDropEvent>
#include <QMimeData>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QWebEngineScript>

#include <algorithm>

namespace {

QUrl webUiUrl()
{
    /* Loaded from static dist. These files are pre-built by Vite. */
    const QString devUrl = qEnvironmentVariable("GXDE_AI_SEE_WEBUI_URL");
    if (!devUrl.isEmpty()) {
        return QUrl(devUrl);
    }
    return QUrl(QStringLiteral("qrc:/web_ui/index.html"));
}

void migrateLegacySettings()
{
    Config *config = Config::instance();
    const QString storedModel = config->get(QStringLiteral("chat/model")).toString();
    if (storedModel == QStringLiteral("deepseek-chat")) {
        config->set(QStringLiteral("chat/model"), QStringLiteral("deepseek-flash"));
        config->sync();
    } else if (storedModel == QStringLiteral("deepseek-reasoner")) {
        config->set(QStringLiteral("chat/model"), QStringLiteral("deepseek-v4-pro"));
        config->sync();
    }
    AiCoreAccountsPanel::importLegacyKey();
}

} // namespace

WebChatWindow::WebChatWindow(QObject *parent)
    : QObject(parent)
    , m_bridge(new ChatBridge(this))
{
    migrateLegacySettings();
    QString skillError;
    if (!GxdeSkill::installForCurrentUser(&skillError))
        qWarning("gxde-ai-see: could not install GXDE OS skill: %s", qPrintable(skillError));
    auto *engine = new QQmlApplicationEngine(this);
    engine->setInitialProperties({
        { QStringLiteral("bridge"), QVariant::fromValue(m_bridge) },
        { QStringLiteral("memoryManager"), QVariant::fromValue(static_cast<QObject *>(new MemoryManager(this))) },
        { QStringLiteral("pageUrl"), webUiUrl() },
        { QStringLiteral("bootstrapScript"), QVariant::fromValue(ChatBridge::bootstrapScript()) },
    });
    engine->loadFromModule("GxdeAiSee", "ChatMainWindow");
    m_window = qobject_cast<QQuickWindow *>(engine->rootObjects().value(0));
    if (!m_window) {
        qWarning("gxde-ai-see: failed to load the chat main window");
        return;
    }
    m_view = m_window->findChild<QQuickItem *>(QStringLiteral("chatWebView"));
    m_window->installEventFilter(this);

    connect(m_bridge, &ChatBridge::permissionPending, this, [this](const QString &title) {
        if (!m_window->isActive()) {
            notifyPermission(title);
        }
    });

    QDBusConnection::sessionBus().connect(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("ActionInvoked"), this,
        SLOT(onNotificationAction(uint, QString)));

    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QPoint center = screen->availableGeometry().center();
        m_window->setPosition(center - QPoint(m_window->width() / 2, m_window->height() / 2));
    }
}

WebChatWindow::~WebChatWindow()
{
    // QQmlApplicationEngine owns the root window. Destroy it before QObject
    // deletes the bridge and memory manager referenced by the QML objects.
    if (auto *engine = findChild<QQmlApplicationEngine *>(QString(), Qt::FindDirectChildrenOnly)) {
        delete engine;
    }
    if (m_notificationId) {
        QDBusMessage close = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("CloseNotification"));
        close << m_notificationId;
        QDBusConnection::sessionBus().send(close);
    }
}

void WebChatWindow::activateForAsk()
{
    if (!m_window)
        return;
    if (m_window->visibility() == QWindow::Minimized)
        m_window->showNormal();
    else
        m_window->show();
    m_window->raise();
    m_window->requestActivate();
}

void WebChatWindow::startConversationWith(const QString &text, const QStringList &files)
{
    activateForAsk();

    /* On the first launch constructing the web view and mapping the window
     * can still be in progress when this method is called from a drop signal.
     * Post the request after the show/activate event has been processed.  The
     * bridge keeps it queued until the web page calls ready(), so this covers
     * both the first launch and a page reload without losing the ask. */
    QTimer::singleShot(0, this, [this, text, files]() {
        if (!m_bridge) {
            return;
        }
        m_bridge->ask(text, files);
    });
}

void WebChatWindow::notifyPermission(const QString &title)
{
    QDBusMessage notification = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    notification << QStringLiteral("gxde-ai-see") << m_notificationId
                 << QStringLiteral("gxde-ai-see") << tr("小埃同学需要你确认")
                 << tr("小埃想要执行：%1\n请回到对话窗口允许或拒绝。").arg(title)
                 << QStringList{ QStringLiteral("default"), tr("查看") } << QVariantMap()
                 << 0;
    QDBusConnection::sessionBus().callWithCallback(notification, this,
                                                   SLOT(onNotificationSent(uint)));
}

bool WebChatWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window || !m_view || event->type() != QEvent::Drop)
        return false;

    auto *drop = static_cast<QDropEvent *>(event);
    const QList<QUrl> urls = drop->mimeData()->urls();
    if (std::none_of(urls.cbegin(), urls.cend(), [](const QUrl &url) { return url.isLocalFile(); })) {
        return false;
    }

    QStringList dropped;
    for (const QUrl &url : urls) {
        dropped.append(url.toString(QUrl::FullyEncoded));
    }
    const QPointF local = m_view->mapFromScene(drop->position());
    if (!m_view->contains(local))
        return false;
    const QPointF at = local / m_view->property("zoomFactor").toReal();
    drop->acceptProposedAction();
    /* end the page's drag as if it left */
    QDragLeaveEvent leave;
    QCoreApplication::sendEvent(watched, &leave);
    Q_EMIT m_bridge->urlsDropped(dropped, at.x(), at.y());
    return true;
}

void WebChatWindow::onNotificationSent(uint id)
{
    m_notificationId = id;
}

void WebChatWindow::onNotificationAction(uint id, const QString &action)
{
    if (id == m_notificationId && !action.isEmpty()) {
        activateForAsk();
        /* the confirmation waits in the conversation of the running turn */
        m_bridge->revealTurn();
    }
}
