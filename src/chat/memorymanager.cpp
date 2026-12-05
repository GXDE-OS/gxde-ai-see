// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#include "memorymanager.h"
#include "memorycontext.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTimer>
#include <memory>
#include <pwd.h>
#include <unistd.h>

void MemoryManager::request(int id, const QString &workspace, const QJsonObject &arguments)
{
    const QString binary = MemoryContext::program();
    if (binary.isEmpty()) {
        QTimer::singleShot(0, this, [this, id] {
            emit replied(id, {}, tr("记忆程序不可用，请检查安装。"));
        });
        return;
    }
    auto *process = new QProcess(this);
    auto completed = std::make_shared<bool>(false);
    const QString action = arguments.value("action").toString();
    auto finish = [this, process, completed, id, action](const QJsonObject &result, const QString &error) {
        if (*completed) return;
        *completed = true;
        if (error.isEmpty() && ((action == "add" && result.value("added_id").toString() != "0" && result.contains("added_id")) ||
            (action == "update" && result.value("updated").toBool()) || (action == "remove" && result.value("removed").toBool())))
            MemoryContext::markChanged();
        emit replied(id, result, error);
        if (process->state() != QProcess::NotRunning) {
            connect(process, &QProcess::finished, process, &QObject::deleteLater);
            process->kill();
        } else {
            process->deleteLater();
        }
    };
    QJsonObject requestArguments = arguments;
    if (action == "add") {
        const auto *user = getpwuid(getuid());
        requestArguments.insert("created_by", user ? QString::fromLocal8Bit(user->pw_name) : qEnvironmentVariable("USER"));
    }
    const bool listing = arguments.value(QStringLiteral("action")).toString() == QStringLiteral("workspaces");
    connect(process, &QProcess::started, process, [process, requestArguments, listing] {
        auto send = [process](const QJsonObject &object) {
            process->write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
        };
        send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"}, {"params", QJsonObject{}}});
        send({{"jsonrpc", "2.0"}, {"id", 2},
              {"method", listing ? "gxde/workspaces" : "tools/call"},
              {"params", listing ? QJsonObject{} : QJsonObject{{"name", "memory"}, {"arguments", requestArguments}}}});
        process->closeWriteChannel();
    });
    connect(process, &QProcess::errorOccurred, process, [process, finish](QProcess::ProcessError) {
        finish({}, process->errorString());
    });
    connect(process, &QProcess::finished, process, [process, finish, listing](int code, QProcess::ExitStatus status) {
        if (code || status != QProcess::NormalExit) {
            const QString detail = QString::fromUtf8(process->readAllStandardError()).left(1500);
            finish({}, detail.isEmpty() ? tr("记忆操作失败，请重试。") : detail);
            return;
        }
        for (const QByteArray &line : process->readAllStandardOutput().split('\n')) {
            const QJsonObject reply = QJsonDocument::fromJson(line).object();
            if (reply.value("id").toInt() != 2) continue;
            if (reply.contains("error")) {
                finish({}, reply.value("error").toObject().value("message").toString());
                return;
            }
            const auto result = reply.value("result").toObject();
            if (listing) { finish(result, {}); return; }
            const auto content = result.value("content").toArray();
            const QString text = content.isEmpty() ? QString() : content.first().toObject().value("text").toString();
            if (result.value("isError").toBool()) { finish({}, text); return; }
            QJsonParseError error;
            const auto data = QJsonDocument::fromJson(text.toUtf8(), &error);
            if (error.error == QJsonParseError::NoError && data.isObject()) finish(data.object(), {});
            else finish({}, tr("记忆程序返回了无效数据。"));
            return;
        }
        finish({}, tr("记忆程序返回了无效数据。"));
    });
    QTimer::singleShot(30000, process, [finish] { finish({}, tr("记忆操作超时，请重试。")); });
    QStringList args{QStringLiteral("--mcp")};
    if (!workspace.isEmpty()) args << QStringLiteral("--workspace") << workspace;
    process->start(binary, args);
}
