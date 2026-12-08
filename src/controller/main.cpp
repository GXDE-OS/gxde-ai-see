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

QJsonObject currentWallpaper()
{
    QProcess process;
    if (isWayland()) {
        process.start("gsettings", {"get", "com.deepin.dde.appearance", "background-uris"});
    } else {
        process.start("gsettings", {"get", "com.deepin.wrap.gnome.desktop.background", "picture-uri"});
    }
    if (!process.waitForFinished(2500) || process.exitCode() != 0)
        return error(QString::fromUtf8(process.readAllStandardError()).trimmed().isEmpty()
                         ? "Unable to read current wallpaper" : QString::fromUtf8(process.readAllStandardError()).trimmed());
    QString uri = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    if (isWayland() && uri.startsWith("['") && uri.endsWith("']")) uri = uri.mid(2, uri.size() - 4);
    else if (uri.startsWith("'") && uri.endsWith("'")) uri = uri.mid(1, uri.size() - 2);
    const QUrl url(uri);
    const QString path = url.isLocalFile() ? url.toLocalFile() : QString();
    return {{"uri", uri}, {"localPath", path}, {"fileExists", !path.isEmpty() && QFileInfo::exists(path)}};
}

QJsonObject setWallpaper(const QString &path)
{
    const QFileInfo file(path);
    if (!file.isAbsolute() || !file.isFile() || !file.isReadable())
        return error("Wallpaper must be an absolute path to a readable local file");
    const QString uri = QUrl::fromLocalFile(file.canonicalFilePath()).toString();
    QStringList args;
    if (isWayland())
        args = {"set", "com.deepin.dde.appearance", "background-uris", "['" + uri + "']"};
    else
        args = {"set", "com.deepin.wrap.gnome.desktop.background", "picture-uri", uri};
    QProcess process;
    process.start("gsettings", args);
    if (!process.waitForFinished(5000) || process.exitCode() != 0)
        return error(QString::fromUtf8(process.readAllStandardError()).trimmed().isEmpty()
                         ? "Unable to set wallpaper" : QString::fromUtf8(process.readAllStandardError()).trimmed());
    QJsonObject actual = currentWallpaper();
    actual.insert("applied", actual.value("uri").toString() == uri);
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
    tools.append(QJsonObject{{"name", "get_wallpaper"}, {"description", "Read the current desktop wallpaper."},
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
