// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <functional>

#include "aicore.h"
#include "chatbridge.h"
#include "config.h"

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qunsetenv("GXDE_AI_CORE_HOME");
    qputenv("XDG_CONFIG_HOME", (home.path() + "/.config").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/.local/share").toUtf8());
    qputenv("GEMINI_FORCE_FILE_STORAGE", "true");
    QCoreApplication app(argc, argv);
    app.setOrganizationName("GXDE");
    app.setApplicationName("gxde-ai-see");
    Config::instance()->init();
    QTextStream out(stdout);
    QProcess server;
    server.start("python3", { QStringLiteral(TESTS_DIR) + "/api/fake_openai.py" });
    QByteArray banner;
    int port = 0;
    while (!port && server.waitForReadyRead(5000)) {
        banner += server.readAllStandardOutput();
        const auto match = QRegularExpression("PORT (\\d+)").match(QString::fromUtf8(banner));
        if (match.hasMatch()) port = match.captured(1).toInt();
    }
    if (!port) return 1;
    ChatBridge bridge;
    QString account;
    QHash<QString, QString> replies;
    QHash<QString, QString> approvals;
    QSet<QString> done, started, firstChunks;
    int phase = -1, failures = 0;
    bool cancelled = false;
    auto check = [&](bool ok, const QString &name) {
        out << (ok ? "PASS " : "FAIL ") << name << "\n";
        out.flush();
        if (!ok) ++failures;
    };
    auto send = [&](const QString &id, const QString &text) {
        bridge.send(id, { QJsonObject{{"role", "user"}, {"content", text}} }, account, id == "left" ? "fake-model" : "fake-model-right", {}, {});
        started.insert(id);
    };
    std::function<void()> next;
    auto maybeNext = [&]() {
        if (done.size() != 2) return;
        check(!bridge.busy(), "busy clears only after both turns end");
        QTimer::singleShot(0, &app, next);
    };
    QObject::connect(&bridge, &ChatBridge::delta, [&](const QString &id, const QString &text) {
        check(started.contains(id), "stream belongs to a started conversation");
        replies[id] += text;
        firstChunks.insert(id);
        if ((phase == 1 || phase == 3) && id == "left" && !cancelled) {
            cancelled = true;
            if (phase == 1) bridge.cancel(id); else bridge.forget(id);
            check(bridge.busy(), "cancelling/deleting one conversation leaves its peer running");
        }
    });
    QObject::connect(&bridge, &ChatBridge::permissionRequested,
                     [&](const QString &id, const QString &key, const QJsonObject &, const QJsonArray &, const QJsonArray &) {
        approvals[id] = key;
        if (approvals.size() == 2) {
            bridge.answerPermission(approvals["right"], "ask_user/submit", {{"0", "answer-right"}});
            bridge.answerPermission(approvals["left"], "ask_user/submit", {{"0", "answer-left"}});
        }
    });
    QObject::connect(&bridge, &ChatBridge::finished, [&](const QString &id, const QString &reason) {
        if (phase == 0 && done.isEmpty()) check(firstChunks.size() == 2, "both streams start before either finishes");
        check(!done.contains(id), "one finish event per conversation");
        done.insert(id);
        if ((phase == 1 || phase == 3) && id == "left") check(reason == "cancelled", "only the selected turn is cancelled");
        else {
            const QString marker = phase == 2 ? "answer-" + id : "parallel " + id;
            check(replies[id].contains(marker), "reply stays in " + id + (replies[id].contains(marker) ? QString() : ": " + replies[id]));
            if (phase != 2)
                check(replies[id].contains(id == "left" ? "model=fake-model " : "model=fake-model-right "), "model selection stays in " + id + ": " + replies[id]);
            const QString other = id == "left" ? "right" : "left";
            check(!replies[id].contains((phase == 2 ? "answer-" : "parallel ") + other) &&
                  !replies[id].contains("SHOULD_NOT_RUN"), "no crossed reply or duplicate prompt");
        }
        maybeNext();
    });
    QObject::connect(&bridge, &ChatBridge::failed, [&](const QString &id, const QString &error) {
        check(phase == 4 && id == "left", "only the failing conversation reports error: " + error);
        done.insert(id);
        maybeNext();
    });
    next = [&]() {
        if (++phase == 5) { AiCore::instance()->stop(); app.exit(failures ? 1 : 0); return; }
        done.clear(); replies.clear(); approvals.clear(); firstChunks.clear(); started.clear(); cancelled = false;
        // Each phase uses new Core sessions while preserving stable UI conversation IDs.
        bridge.forget("left"); bridge.forget("right");
        send("left", phase == 2 ? "parallel permission left" : phase == 4 ? "parallel error" : "parallel left");
        send("right", phase == 2 ? "parallel permission right" : phase == 4 ? "parallel right survivor" : "parallel right");
        if (phase == 0) send("left", "SHOULD_NOT_RUN");
    };
    AiCore::instance()->saveAccount({{"name", "parallel-test"}, {"providerId", "custom"}, {"protocol", "openai"},
        {"baseUrl", QString("http://127.0.0.1:%1/v1").arg(port)}, {"model", "fake-model"},
        {"models", QJsonArray{QJsonObject{{"id", "fake-model"}}, QJsonObject{{"id", "fake-model-right"}}}}}, "fake-key",
        [&](const QJsonValue &result, const QString &error) {
            if (!error.isEmpty()) { app.exit(1); return; }
            account = result.toObject()["account"].toObject()["id"].toString();
            AiCore::instance()->activateAccount(account, {}, [&](const QJsonValue &, const QString &error) {
                if (!error.isEmpty()) app.exit(1); else next();
            });
        });
    QTimer::singleShot(120000, &app, [&]() { check(false, "parallel test timed out"); app.exit(1); });
    return app.exec();
}
