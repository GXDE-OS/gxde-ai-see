// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the real ELF, ChatClient, ACP Core and fake provider in an isolated HOME.
#include "chat/memorycontext.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include "chatclient.h"
#include "config.h"
#include "memorycontext.h"

int main(int argc, char **argv)
{
    QTemporaryDir home;
    if (!home.isValid()) return 1;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + "/cache").toUtf8());
    qputenv("GEMINI_FORCE_FILE_STORAGE", "true");
    qunsetenv("GXDE_AI_CORE_HOME");
    QCoreApplication app(argc, argv);
    app.setOrganizationName("GXDE");
    app.setApplicationName("gxde-ai-see");
    Config::instance()->init();
    QTextStream out(stdout);
    const QString binary = MemoryContext::program();
    if (binary.isEmpty() || AiCore::program().isEmpty()) {
        out << "SKIP native memory ELF and Core are required\n";
        return 77;
    }
    qputenv("GXDE_AI_MEMORY_PROGRAM", binary.toUtf8());
    const QString left = home.path() + "/workspace left";
    const QString right = home.path() + "/workspace right";
    QDir().mkpath(left);
    QDir().mkpath(right);
    // Seed memory via the same MCP API the model will call.
    auto seed = [&](const QString &scope, const QString &content, const QString &workspace) {
        QProcess process;
        QStringList args{ "--mcp" };
        if (!workspace.isEmpty()) args << "--workspace" << workspace;
        process.start(binary, args);
        QJsonObject request{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
            {"params", QJsonObject{{"name", "memory"}, {"arguments", QJsonObject{
                {"action", "add"}, {"scope", scope}, {"content", content}, {"created_by", "test-fixture"}}}}}};
        process.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
        process.closeWriteChannel();
        if (!process.waitForFinished(10000)) return false;
        const auto response = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        return process.exitCode() == 0 && response.contains("result") &&
            !response["result"].toObject()["isError"].toBool();
    };
    if (!seed("global", "MEMORY_GLOBAL_MARKER", {}) ||
        !seed("project", "WORKSPACE_LEFT_MARKER", left) ||
        !seed("project", "WORKSPACE_RIGHT_MARKER", right)) {
        out << "FAIL seed memory\n";
        return 1;
    }
    QProcess api;
    api.start("python3", {QStringLiteral(TESTS_DIR) + "/api/fake_openai.py"});
    QByteArray banner;
    int port = 0;
    while (port == 0 && api.waitForReadyRead(5000)) {
        banner += api.readAllStandardOutput();
        const auto match = QRegularExpression("PORT (\\d+)").match(QString::fromUtf8(banner));
        if (match.hasMatch()) port = match.captured(1).toInt();
    }
    if (port == 0) return 1;
    QEventLoop auth;
    QString error;
    AiCore::instance()->saveAccount({{"name", "memory-test"}, {"providerId", "custom"},
        {"protocol", "openai"}, {"baseUrl", QString("http://127.0.0.1:%1/v1").arg(port)},
        {"models", QJsonArray{QJsonObject{{"id", "fake-model"}}}}, {"model", "fake-model"}},
        "fake-key", [&](const QJsonValue &result, const QString &saveError) {
            if (!saveError.isEmpty()) { error = saveError; auth.quit(); return; }
            AiCore::instance()->activateAccount(result.toObject()["account"].toObject()["id"].toString(), {},
                [&](const QJsonValue &, const QString &activateError) { error = activateError; auth.quit(); });
        });
    QTimer::singleShot(30000, &auth, &QEventLoop::quit);
    auth.exec();
    if (!error.isEmpty()) { out << "FAIL auth: " << error << '\n'; return 1; }
    ChatClient client;
    client.setMode("yolo");
    int failures = 0;
    auto turn = [&](const QString &id, const QVector<ChatMessage> &history,
                    const QString &workspace, bool code) {
        QEventLoop loop;
        QString answer;
        QString failure;
        auto delta = QObject::connect(&client, &ChatClient::delta, &loop, [&](const QString &part) { answer += part; });
        auto done = QObject::connect(&client, &ChatClient::finished, &loop, &QEventLoop::quit);
        auto failed = QObject::connect(&client, &ChatClient::failed, &loop, [&](const QString &why) { failure = why; loop.quit(); });
        auto permission = QObject::connect(&client, &ChatClient::permissionRequested, &loop,
            [&](const QString &key, const AiCorePermission &request) {
                for (const auto &option : request.options) {
                    if (option["kind"].toString() == "allow_once") {
                        client.answerPermission(key, option["optionId"].toString());
                        return;
                    }
                }
                client.answerPermission(key, {});
            });
        QTimer::singleShot(30000, &loop, [&]() { failure = "timeout"; loop.quit(); });
        client.send(id, history, {}, workspace, code);
        loop.exec();
        QObject::disconnect(delta); QObject::disconnect(done); QObject::disconnect(failed); QObject::disconnect(permission);
        if (!failure.isEmpty()) { ++failures; out << "FAIL turn " << id << ": " << failure << '\n'; }
        return answer;
    };
    auto user = [](QString text) { return ChatMessage{"user", text}; };
    auto check = [&](const QString &name, const QString &answer, bool snapshot, bool global,
                     bool leftMemory, bool rightMemory, const QJsonArray &scopes, bool reminder = true) {
        const QJsonObject data = QJsonDocument::fromJson(answer.toUtf8()).object();
        const bool ok = !data.isEmpty() && data["snapshot"].toBool() == snapshot &&
            data["global"].toBool() == global && data["left"].toBool() == leftMemory &&
            data["right"].toBool() == rightMemory && data["scopes"].toArray() == scopes &&
            data["reminder"].toBool() == reminder && data["creator_hint"].toBool() == reminder;
        out << (ok ? "PASS " : "FAIL ") << name << ": " << answer << '\n';
        out.flush();
        if (!ok) ++failures;
    };
    const QString first = turn("chat", {user("memory inspect first")}, {}, false);
    check("chat global snapshot", first, true, true, false, false, {"global"});
    const QString followup = turn("chat", {user("memory inspect first"),
        {"assistant", first}, user("memory inspect followup")}, {}, false);
    check("follow-up reminder only", followup, false, false, false, false, {"global"});
    MemoryContext::markChanged();
    check("manual changes refresh existing conversation", turn("chat", {user("memory inspect first"),
        {"assistant", first}, user("memory inspect followup"), {"assistant", followup},
        user("memory inspect edited")}, {}, false), true, true, false, false, {"global"});
    check("code left", turn("left", {user("memory inspect left")}, left, true),
        true, true, true, false, {"global", "project"});
    check("code right", turn("right", {user("memory inspect right")}, right, true),
        true, true, false, true, {"global", "project"});
    check("code without workspace", turn("none", {user("memory inspect none")}, {}, true),
        true, true, false, false, {"global"});
    turn("writer", {user("memory add global")}, {}, false);
    const QString saved = turn("reader", {user("memory inspect saved")}, {}, false);
    const bool modelSaved = QJsonDocument::fromJson(saved.toUtf8()).object()["saved"].toBool();
    out << (modelSaved ? "PASS " : "FAIL ") << "model can save memory\n";
    if (!modelSaved) ++failures;
    qputenv("GXDE_AI_MEMORY_PROGRAM", "/does-not-exist");
    check("missing ELF disables memory", turn("missing", {user("memory inspect missing")}, {}, false),
        false, false, false, false, {}, false);
    qputenv("GXDE_AI_MEMORY_PROGRAM", "/usr/bin/false");
    check("failed native backend disables memory", turn("failed-backend", {user("memory inspect failed")}, {}, false),
        false, false, false, false, {}, false);
    QFile script(home.path() + "/fake-memory");
    if (!script.open(QIODevice::WriteOnly)) return 1;
    script.write("#!/bin/sh\necho fake\n");
    script.close();
    script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("GXDE_AI_MEMORY_PROGRAM", script.fileName().toUtf8());
    if (!MemoryContext::program().isEmpty()) { ++failures; out << "FAIL script accepted as ELF\n"; }
    AiCore::instance()->stop();
    api.kill(); api.waitForFinished(1000);
    return failures ? 1 : 0;
}
