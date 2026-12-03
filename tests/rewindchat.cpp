// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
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
    const QString workspace = home.path() + "/workspace";
    QDir().mkpath(workspace);
    const QString marker = workspace + "/subagent-marker";
    ChatBridge bridge;
    bridge.setMode("yolo");
    QString account;
    int phase = 0, failures = 0;
    auto check = [&](bool ok, const QString &name) {
        out << (ok ? "PASS " : "FAIL ") << name << "\n";
        out.flush();
        if (!ok) ++failures;
    };
    auto send = [&]() {
        bridge.send("code-history", {QJsonObject{{"role", "user"}, {"content", "delegate test"}}},
                    account, "fake-model", {}, workspace, true);
    };
    QObject::connect(&bridge, &ChatBridge::failed, [&](const QString &, const QString &error) {
        check(false, error);
        app.exit(1);
    });
    QObject::connect(&bridge, &ChatBridge::finished, [&](const QString &, const QString &) {
        check(QFile::exists(marker), "child shell tool created its workspace file");
        if (phase == 0) {
            // The file journal must survive a real Core process restart.
            AiCore::instance()->stop();
            bridge.rewindHistory(77, "code-history", workspace, 0, true);
        } else {
            QFile file(marker);
            file.open(QIODevice::WriteOnly);
            file.write("user edit\n");
            file.close();
            bridge.rewindHistory(78, "code-history", workspace, 0, true);
        }
    });
    QObject::connect(&bridge, &ChatBridge::replied, [&](int id, const QVariant &, const QString &error) {
        if (id == 77) {
            check(error.isEmpty() && !QFile::exists(marker), "rewind survives restart and removes only recorded changes: " + error);
            phase = 1;
            send();
        } else if (id == 78) {
            QFile file(marker);
            file.open(QIODevice::ReadOnly);
            check(error.contains("conflict") && file.readAll() == "user edit\n", "conflicting user edits stay intact");
            bridge.rewindHistory(79, "code-history", workspace, 0, false);
        } else if (id == 79) {
            check(error.isEmpty() && QFile::exists(marker), "history-only rewind preserves files");
            AiCore::instance()->stop();
            app.exit(failures ? 1 : 0);
        }
    });
    AiCore::instance()->saveAccount({{"name", "rewind-test"}, {"providerId", "custom"}, {"protocol", "openai"},
        {"baseUrl", QString("http://127.0.0.1:%1/v1").arg(port)}, {"model", "fake-model"},
        {"models", QJsonArray{QJsonObject{{"id", "fake-model"}}}}}, "fake-key",
        [&](const QJsonValue &result, const QString &error) {
            if (!error.isEmpty()) { app.exit(1); return; }
            account = result.toObject()["account"].toObject()["id"].toString();
            AiCore::instance()->activateAccount(account, {}, [&](const QJsonValue &, const QString &error) {
                if (!error.isEmpty()) app.exit(1); else send();
            });
        });
    QTimer::singleShot(90000, &app, [&]() { check(false, "rewind test timed out"); app.exit(1); });
    return app.exec();
}
