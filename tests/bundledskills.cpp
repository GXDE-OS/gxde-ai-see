// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Real Core discovery from a staged package, without touching the user's HOME.
#include "chat/aicore.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("GEMINI_CLI_HOME", home.path().toUtf8());
    qputenv("GEMINI_FORCE_FILE_STORAGE", "true");
    qunsetenv("GXDE_AI_CORE_HOME");
    qputenv("XDG_DATA_DIRS", argv[1]);
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    QCoreApplication app(argc, argv);
    if (AiCore::program().isEmpty()) return 77;
    auto require = [](bool ok, const QString &message) {
        if (!ok) { QTextStream(stderr) << message << Qt::endl; qFatal("Bundled Skill test failed"); }
    };
    auto call = [&](const QString &method, QJsonObject params) {
        QEventLoop loop;
        QJsonValue result;
        QString error;
        bool finished = false;
        AiCore::instance()->call(method, params, [&](const QJsonValue &value, const QString &failure) {
            result = value; error = failure; finished = true; loop.quit();
        });
        QTimer::singleShot(30000, &loop, &QEventLoop::quit);
        if (!finished) loop.exec();
        require(finished && error.isEmpty(), error.isEmpty() ? "Core request timed out" : error);
        return result.toObject();
    };
    const QString name = QStringLiteral("gxde-wayland-computer-control");
    const QJsonObject scope{{"scope", "user"}};
    auto listed = call("gxde-ai-core/skills/list", scope);
    auto records = listed.value("skills").toArray();
    require(records.size() == 1 && records[0].toObject().value("name") == name, "Installed Skill was not auto-discovered");
    const QString link = QDir(listed.value("directory").toString()).filePath(name);
    require(QFileInfo(link).isSymLink(), "Registration should reference package files");
    const QString target = QFileInfo(link).symLinkTarget();
    require(QFileInfo::exists(target + "/../../../../libexec/gxde-ai-see/input_client"), "Packaged native client missing");
    QProcess probe;
    auto probeEnv = QProcessEnvironment::systemEnvironment();
    probeEnv.insert("PATH", QDir(QString::fromLocal8Bit(argv[1])).filePath("../../tools"));
    probeEnv.insert("XDG_RUNTIME_DIR", home.path());
    probeEnv.insert("WAYLAND_DISPLAY", "no-test-compositor");
    probeEnv.remove("WAYLAND_SOCKET");
    probe.setProcessEnvironment(probeEnv);
    probe.start(link + "/scripts/input-client.sh", {"--probe"});
    require(probe.waitForFinished(5000) && probe.exitCode() == 1 &&
        probe.readAllStandardOutput().contains("wayland_connect_failed"),
        "Registered symlink did not resolve packaged client without a compiler");

    call("gxde-ai-core/skills/setEnabled", {{"name", name}, {"enabled", false}});
    AiCore::instance()->stop();
    listed = call("gxde-ai-core/skills/list", scope);
    require(!listed.value("skills").toArray()[0].toObject().value("enabled").toBool(), "Restart re-enabled a disabled Skill");
    require(QFileInfo(link).symLinkTarget() == target, "Restart changed registration");
    AiCore::instance()->stop();
    require(QFile::remove(link) && QDir().mkpath(link), "Cannot create user override");
    QFile custom(link + "/SKILL.md");
    require(custom.open(QIODevice::WriteOnly), "Cannot write override");
    custom.write("---\nname: gxde-wayland-computer-control\ndescription: User override\n---\nCustom instructions.\n");
    custom.close();
    records = call("gxde-ai-core/skills/list", scope).value("skills").toArray();
    require(records.size() == 1 && records[0].toObject().value("description") == "User override", "Bundled registration overwrote user data");
    require(!QFileInfo(link).isSymLink(), "Override replaced with link");
    require(QFileInfo::exists(target + "/SKILL.md"), "Package resources were modified");
    AiCore::instance()->stop();
    require(QDir(link).removeRecursively(), "Cannot remove fixture override");
    const QString alias = home.path() + "/.agents/skills/" + name;
    require(QDir().mkpath(alias), "Cannot create alias fixture");
    QFile aliasSkill(alias + "/SKILL.md");
    require(aliasSkill.open(QIODevice::WriteOnly), "Cannot write alias");
    aliasSkill.write("---\nname: gxde-wayland-computer-control\ndescription: Alias override\n---\nCustom alias.\n");
    aliasSkill.close();
    records = call("gxde-ai-core/skills/list", scope).value("skills").toArray();
    require(records.size() == 1 && !records[0].toObject().value("managed").toBool(), "Alias Skill was duplicated by registration");
    require(!QFileInfo::exists(link), "Registration shadowed a user alias");

    AiCore::instance()->stop();
    QTextStream(stdout) << "PASS bundled Skill: staged installation, real Core discovery, restart, disable and user override" << Qt::endl;
}
