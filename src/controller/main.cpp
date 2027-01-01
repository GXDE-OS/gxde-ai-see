// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTextStream>
#include <QUrl>

#include <unistd.h>

#include "wallpaperutils.h"

namespace {

const QStringList kModules = {"accounts", "cloudsync", "display", "defapp", "personalization",
                              "network", "bluetooth", "sound", "datetime", "power", "mouse",
                              "keyboard", "wacom", "update", "systeminfo"};

QJsonObject error(const QString &message)
{
    return {{"error", message}};
}

QJsonObject systemStatus()
{
    QFile loadFile("/proc/loadavg");
    QFile memFile("/proc/meminfo");
    if (!loadFile.open(QIODevice::ReadOnly) || !memFile.open(QIODevice::ReadOnly))
        return error("Unable to read procfs system status");
    const QString load = QString::fromUtf8(loadFile.readAll()).trimmed();
    const QString mem = QString::fromUtf8(memFile.readAll());
    QJsonObject memory;
    for (const QString &line : mem.split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0) continue;
        const QString key = line.left(colon);
        if (key == "MemTotal" || key == "MemAvailable" || key == "SwapTotal" || key == "SwapFree") {
            const QStringList fields = line.mid(colon + 1).simplified().split(' ');
            if (fields.size() >= 2) memory.insert(key, fields.at(0).toLongLong() * 1024);
        }
    }
    const QStringList fields = load.split(' ');
    if (fields.size() < 3) return error("Invalid /proc/loadavg data");
    return {{"loadAverage", QJsonArray{fields.at(0), fields.at(1), fields.at(2)}},
            {"loadAverageWindowSeconds", QJsonArray{60, 300, 900}},
            {"runnableProcesses", fields.value(3).section('/', 0, 0)},
            {"processCount", fields.value(3).section('/', 1, 1)},
            {"memoryBytes", memory}};
}

bool isWayland()
{
    return !qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty();
}

struct CommandResult {
    bool ok = false;
    QString output;
    QString error;
};

CommandResult runCommand(const QString &program, const QStringList &arguments, int timeoutMs = 2500)
{
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished();
        return {false, QString(), QStringLiteral("Timed out running ") + program};
    }
    CommandResult result;
    result.output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    result.error = QString::fromUtf8(process.readAllStandardError()).trimmed();
    result.ok = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    return result;
}

QStringList gsettingsValue(const QString &schema, const QString &key, QString *failure = nullptr)
{
    const CommandResult result = runCommand(QStringLiteral("gsettings"), {QStringLiteral("get"), schema, key});
    if (!result.ok) {
        if (failure) *failure = result.error.isEmpty() ? QStringLiteral("Unable to read ") + key : result.error;
        return {};
    }
    return Wallpaper::parseGsettingsStrings(result.output);
}

QJsonObject currentWallpaper()
{
    const bool wayland = isWayland();
    const QString schema = wayland ? QStringLiteral("com.deepin.dde.appearance")
                                   : QStringLiteral("com.deepin.wrap.gnome.desktop.background");
    const QString key = wayland ? QStringLiteral("background-uris") : QStringLiteral("picture-uri");
    QString failure;
    const QStringList uris = gsettingsValue(schema, key, &failure);
    if (!failure.isEmpty()) return error(failure);
    if (uris.isEmpty()) return error(QStringLiteral("No current wallpaper is configured"));

    /* index 0 是当前显示图；其余条目是其它工作区的背景，单列出来避免被当成轮播列表。 */
    QJsonObject result = Wallpaper::entryJson(Wallpaper::entryFromUri(uris.value(0)));
    QJsonArray workspaces;
    for (int index = 0; index < uris.size(); ++index) {
        QJsonObject item = Wallpaper::entryJson(Wallpaper::entryFromUri(uris.at(index)));
        item.insert(QStringLiteral("index"), index);
        workspaces.append(item);
    }
    result.insert(QStringLiteral("workspaces"), workspaces);
    const QString policy = gsettingsValue(QStringLiteral("com.deepin.dde.appearance"),
                                          QStringLiteral("wallpaper-slideshow")).value(0);
    result.insert(QStringLiteral("slideshow"), Wallpaper::slideshowReport(policy));
    return result;
}

QJsonObject setWallpaper(const QString &path)
{
    const QFileInfo file(path);
    if (!file.isAbsolute() || !file.isFile() || !file.isReadable())
        return error("Wallpaper must be an absolute path to a readable local file");
    const QString canonical = file.canonicalFilePath();
    const QString uri = QUrl::fromLocalFile(canonical).toString();
    QStringList args;
    if (isWayland()) {
        /* 只替换当前工作区（background-uris[0]），保留其它工作区的条目。 */
        const QStringList existing = gsettingsValue(QStringLiteral("com.deepin.dde.appearance"),
                                                    QStringLiteral("background-uris"));
        QStringList uris{uri};
        for (int index = 1; index < existing.size(); ++index) uris.append(existing.at(index));
        args = {QStringLiteral("set"), QStringLiteral("com.deepin.dde.appearance"),
                QStringLiteral("background-uris"), Wallpaper::gvariantStringArray(uris)};
    } else {
        args = {QStringLiteral("set"), QStringLiteral("com.deepin.wrap.gnome.desktop.background"),
                QStringLiteral("picture-uri"), Wallpaper::quoteGVariantString(uri)};
    }
    const CommandResult result = runCommand(QStringLiteral("gsettings"), args, 5000);
    if (!result.ok)
        return error(result.error.isEmpty() ? QStringLiteral("Unable to set wallpaper") : result.error);
    QJsonObject actual = currentWallpaper();
    actual.insert("applied", actual.value("localPath").toString() == canonical);
    if (!actual.value("applied").toBool()) actual.insert("error", "Wallpaper write could not be verified");
    return actual;
}

QJsonObject openControlCenter(const QString &module)
{
    if (!kModules.contains(module)) return error("Unknown control center module");
    const QDBusMessage message = QDBusMessage::createMethodCall(
        "com.deepin.dde.ControlCenter", "/com/deepin/dde/ControlCenter",
        "com.deepin.dde.ControlCenter", "ShowModule");
    QDBusMessage request = message;
    request << module;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(request, QDBus::Block, 3000);
    if (reply.type() == QDBusMessage::ErrorMessage) return error(reply.errorMessage());
    return {{"opened", true}, {"module", module}};
}

QJsonObject invoke(const QString &tool, const QJsonObject &args)
{
    if (tool == "get_system_status") return systemStatus();
    if (tool == "get_wallpaper") return currentWallpaper();
    if (tool == "open_control_center") return openControlCenter(args.value("module").toString());
    if (tool == "set_wallpaper") return setWallpaper(args.value("path").toString());
    return error("Unknown gxde-ai-controller command");
}

QJsonObject emptyInputSchema()
{
    return {{"type", "object"}, {"properties", QJsonObject{}}, {"additionalProperties", false}};
}

QJsonObject annotations(bool readOnly)
{
    return {{"readOnlyHint", readOnly}, {"destructiveHint", false}};
}

QJsonObject inputSchemaWithProperty(const QString &name, const QJsonObject &property)
{
    return {{"type", "object"},
            {"properties", QJsonObject{{name, property}}},
            {"required", QJsonArray{name}},
            {"additionalProperties", false}};
}

QJsonArray toolList()
{
    QJsonArray tools;
    tools.append(QJsonObject{{"name", "get_system_status"}, {"description", "Read load average and memory usage."},
                             {"inputSchema", emptyInputSchema()}, {"annotations", annotations(true)}});
    tools.append(QJsonObject{{"name", "get_wallpaper"}, {"description", "Read the current desktop wallpaper, per-workspace backgrounds, and slideshow state."},
                             {"inputSchema", emptyInputSchema()}, {"annotations", annotations(true)}});
    tools.append(QJsonObject{{"name", "open_control_center"}, {"description", "Open a GXDE Control Center module without changing settings."},
                             {"inputSchema", inputSchemaWithProperty("module", {{"type", "string"}, {"enum", QJsonArray::fromStringList(kModules)}})},
                             {"annotations", annotations(true)}});
    tools.append(QJsonObject{{"name", "set_wallpaper"}, {"description", "Set the desktop wallpaper to a readable local image path."},
                             {"inputSchema", inputSchemaWithProperty("path", {{"type", "string"}})},
                             {"annotations", annotations(false)}});
    return tools;
}

QJsonObject rpc(const QJsonObject &request)
{
    const QJsonValue id = request.value("id");
    auto protocolError = [&id](int code, const QString &message) {
        return QJsonObject{{"jsonrpc", "2.0"}, {"id", id},
                           {"error", QJsonObject{{"code", code}, {"message", message}}}};
    };
    if (request.value("jsonrpc").toString() != QStringLiteral("2.0") ||
        !request.value("method").isString()) {
        return protocolError(-32600, QStringLiteral("Invalid Request"));
    }
    const QString method = request.value("method").toString();
    const QJsonValue paramsValue = request.value("params");
    if (!paramsValue.isUndefined() && !paramsValue.isObject())
        return protocolError(-32600, QStringLiteral("Invalid params"));
    const QJsonObject params = paramsValue.toObject();
    QJsonObject result;
    if (method == "initialize") {
        result = {{"protocolVersion", "2024-11-05"}, {"capabilities", QJsonObject{{"tools", QJsonObject{}}}},
                  {"serverInfo", QJsonObject{{"name", "gxde_system"}, {"version", "1.0.0"}}}};
    } else if (method == "notifications/initialized") {
        return {};
    } else if (method == "tools/list") {
        result = {{"tools", toolList()}};
    } else if (method == "tools/call") {
        if (!params.value("name").isString() || params.value("name").toString().isEmpty())
            return protocolError(-32602, QStringLiteral("tools/call requires a tool name"));
        const QJsonValue arguments = params.value("arguments");
        if (!arguments.isUndefined() && !arguments.isObject())
            return protocolError(-32602, QStringLiteral("tools/call arguments must be an object"));
        const QJsonObject value = invoke(params.value("name").toString(), arguments.toObject());
        const bool failed = value.contains("error");
        result = {{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact))}}}}, {"isError", failed}};
    } else if (method == "ping") {
        result = {};
    } else {
        return {{"jsonrpc", "2.0"}, {"id", id}, {"error", QJsonObject{{"code", -32601}, {"message", "Method not found"}}}};
    }
    if (!request.contains("id")) return {};
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
}

int runMcp()
{
    QTextStream in(stdin, QIODevice::ReadOnly);
    QTextStream out(stdout, QIODevice::WriteOnly);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(line.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) continue;
        const QJsonObject response = rpc(document.object());
        if (!response.isEmpty()) {
            out << QJsonDocument(response).toJson(QJsonDocument::Compact) << '\n';
            out.flush();
        }
    }
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() == 1 || args.at(1) == "mcp") return runMcp();
    if (args.size() == 2 && (args.at(1) == "--version" || args.at(1) == "version")) {
        QTextStream(stdout) << "gxde-ai-controller 1.0.0\n";
        return 0;
    }
    if (args.size() == 2 && args.at(1) == "status") {
        const QJsonObject result = systemStatus();
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Indented);
        return result.contains("error") ? 1 : 0;
    }
    if (args.size() == 2 && args.at(1) == "wallpaper") {
        const QJsonObject result = currentWallpaper();
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Indented);
        return result.contains("error") ? 1 : 0;
    }
    if (args.at(1) == "set-wallpaper" && args.size() == 3) {
        const QJsonObject result = setWallpaper(args.at(2));
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Indented);
        return result.value("error").isUndefined() && result.value("applied").toBool() ? 0 : 1;
    }
    if (args.at(1) == "open-control-center" && args.size() == 3) {
        const QJsonObject result = openControlCenter(args.at(2));
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Indented);
        return result.contains("error") ? 1 : 0;
    }
    QTextStream(stderr) << "Usage: gxde-ai-controller [mcp|status|wallpaper|set-wallpaper PATH|open-control-center MODULE]\n";
    return 2;
}
