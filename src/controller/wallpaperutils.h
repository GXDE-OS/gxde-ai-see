// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace Wallpaper {

/**
 * 解析 gsettings 输出的 GVariant 文本（'...' 或 ['...', '...']），返回其中的字符串。
 * background-uris 是多工作区列表，必须把每个条目拆开，不能整体当作一个路径。
 */
inline QStringList parseGsettingsStrings(const QString &text)
{
    QStringList values;
    QString current;
    bool inString = false;
    for (int index = 0; index < text.size(); ++index) {
        const QChar character = text.at(index);
        if (!inString) {
            if (character == QLatin1Char('\'')) {
                inString = true;
                current.clear();
            }
            continue;
        }
        if (character == QLatin1Char('\\') && index + 1 < text.size()) {
            const QChar escaped = text.at(++index);
            switch (escaped.unicode()) {
            case 'a': current.append(QLatin1Char('\a')); break;
            case 'b': current.append(QLatin1Char('\b')); break;
            case 'f': current.append(QLatin1Char('\f')); break;
            case 'n': current.append(QLatin1Char('\n')); break;
            case 'r': current.append(QLatin1Char('\r')); break;
            case 't': current.append(QLatin1Char('\t')); break;
            case 'v': current.append(QLatin1Char('\v')); break;
            case '\\': current.append(QLatin1Char('\\')); break;
            case '\'': current.append(QLatin1Char('\'')); break;
            case '"': current.append(QLatin1Char('"')); break;
            case 'u':
            case 'U': {
                const int digits = escaped == QLatin1Char('u') ? 4 : 8;
                bool ok = false;
                const uint code = text.mid(index + 1, digits).toUInt(&ok, 16);
                if (ok && code <= 0x10FFFF) {
                    if (code <= 0xFFFF) current.append(QChar(code));
                    else {
                        current.append(QChar::highSurrogate(code));
                        current.append(QChar::lowSurrogate(code));
                    }
                    index += digits;
                } else {
                    current.append(escaped);
                }
                break;
            }
            default: current.append(escaped); break;
            }
            continue;
        }
        if (character == QLatin1Char('\'')) {
            values.append(current);
            current.clear();
            inString = false;
            continue;
        }
        current.append(character);
    }
    return values;
}

/** 把字符串编码成 GVariant 文本里的单引号字符串。 */
inline QString quoteGVariantString(const QString &value)
{
    QString escaped;
    escaped.reserve(value.size());
    for (const QChar character : value) {
        switch (character.unicode()) {
        case '\\': escaped += QStringLiteral("\\\\"); break;
        case '\'': escaped += QStringLiteral("\\'"); break;
        case '\n': escaped += QStringLiteral("\\n"); break;
        case '\r': escaped += QStringLiteral("\\r"); break;
        case '\t': escaped += QStringLiteral("\\t"); break;
        default: escaped += character; break;
        }
    }
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

inline QString gvariantStringArray(const QStringList &values)
{
    QStringList quoted;
    quoted.reserve(values.size());
    for (const QString &value : values) quoted.append(quoteGVariantString(value));
    return QLatin1Char('[') + quoted.join(QStringLiteral(", ")) + QLatin1Char(']');
}

struct Entry {
    QString uri;
    QString localPath;
    bool fileExists = false;
};

/** 将 URI 解码成本地路径再检查存在性（处理百分号编码、中文和空格）。 */
inline Entry entryFromUri(const QString &uri)
{
    Entry entry;
    entry.uri = uri;
    const QUrl url(uri);
    if (url.isLocalFile()) entry.localPath = url.toLocalFile();
    else if (QDir::isAbsolutePath(uri)) entry.localPath = uri;
    entry.fileExists = !entry.localPath.isEmpty() && QFileInfo::exists(entry.localPath);
    return entry;
}

inline QJsonObject entryJson(const Entry &entry)
{
    return {{QStringLiteral("uri"), entry.uri},
            {QStringLiteral("localPath"), entry.localPath},
            {QStringLiteral("fileExists"), entry.fileExists}};
}

inline QString configDirectory()
{
    const QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString root = base.isEmpty() ? QDir::homePath() + QStringLiteral("/.config") : base;
    return root + QStringLiteral("/GXDE/gxde-wallpaper-chooser");
}

inline QJsonObject readJsonObject(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return {};
    return document.object();
}

struct SlideshowPolicy {
    QString raw;
    bool enabled = false;
    int intervalSeconds = 0;
};

/** 与 gxde-daemon wallpaper-slideshow 的 parse_policy 对齐："" 关闭，秒数/login/wakeup 开启。 */
inline SlideshowPolicy parseSlideshowPolicy(const QString &value)
{
    SlideshowPolicy policy;
    policy.raw = value.trimmed();
    if (policy.raw.isEmpty()) return policy;
    if (policy.raw == QStringLiteral("login") || policy.raw == QStringLiteral("wakeup")) {
        policy.enabled = true;
        return policy;
    }
    bool ok = false;
    const int seconds = policy.raw.toInt(&ok);
    if (ok && seconds > 0) {
        policy.enabled = true;
        policy.intervalSeconds = seconds;
    }
    return policy;
}

/**
 * 生成 get_wallpaper 的 slideshow 字段。
 * policyValue 来自 gsettings com.deepin.dde.appearance wallpaper-slideshow；
 * source/order/历史读取 slideshow-state.json（插件实际状态），缺省回退 slideshow.json。
 */
inline QJsonObject slideshowReport(const QString &policyValue)
{
    const QString directory = configDirectory();
    const QJsonObject state = readJsonObject(directory + QStringLiteral("/slideshow-state.json"));
    const QJsonObject config = readJsonObject(directory + QStringLiteral("/slideshow.json"));
    const QJsonObject folders = readJsonObject(directory + QStringLiteral("/folders.json"));
    const QJsonObject categories = readJsonObject(directory + QStringLiteral("/categories.json"));

    const SlideshowPolicy policy = parseSlideshowPolicy(policyValue);

    QString source = state.value(QStringLiteral("source")).toString();
    if (source.isEmpty()) source = config.value(QStringLiteral("source")).toString();
    if (source.isEmpty()) source = QStringLiteral("all");
    QString order = state.value(QStringLiteral("order")).toString();
    if (order.isEmpty()) order = config.value(QStringLiteral("order")).toString();
    if (order.isEmpty()) order = QStringLiteral("random");

    const bool directorySource = source.startsWith(QStringLiteral("dir:"));
    const bool categorySource = source.startsWith(QStringLiteral("category:"));
    QString mode = QStringLiteral("single");
    if (policy.enabled) {
        if (directorySource)
            mode = order == QStringLiteral("random") ? QStringLiteral("directory-random") : QStringLiteral("directory");
        else
            mode = QStringLiteral("fixed-list");
    }

    QString sourceType = source;
    if (directorySource) sourceType = QStringLiteral("dir");
    else if (categorySource) sourceType = QStringLiteral("category");

    QJsonObject report;
    report.insert(QStringLiteral("enabled"), policy.enabled);
    report.insert(QStringLiteral("mode"), mode);
    report.insert(QStringLiteral("policy"), policy.raw);
    if (policy.intervalSeconds > 0)
        report.insert(QStringLiteral("intervalSeconds"), policy.intervalSeconds);
    report.insert(QStringLiteral("source"), source);
    report.insert(QStringLiteral("sourceType"), sourceType);
    report.insert(QStringLiteral("order"), order);
    if (directorySource) report.insert(QStringLiteral("sourceDirectory"), source.mid(4));
    if (categorySource) {
        const QString name = source.mid(9);
        report.insert(QStringLiteral("category"), name);
        const QJsonArray list = categories.value(QStringLiteral("categories")).toArray();
        for (const QJsonValue &value : list) {
            const QJsonObject category = value.toObject();
            if (category.value(QStringLiteral("name")).toString() == name) {
                report.insert(QStringLiteral("categoryPaths"), category.value(QStringLiteral("paths")).toArray());
                break;
            }
        }
    }
    report.insert(QStringLiteral("lockFollow"), config.value(QStringLiteral("lockFollow")).toBool(false));
    report.insert(QStringLiteral("folders"), folders.value(QStringLiteral("folders")).toArray());
    report.insert(QStringLiteral("showed"), state.value(QStringLiteral("showed")).toArray());
    if (state.contains(QStringLiteral("last_change")))
        report.insert(QStringLiteral("lastChange"), state.value(QStringLiteral("last_change")));
    if (state.contains(QStringLiteral("last_file")))
        report.insert(QStringLiteral("lastFile"), state.value(QStringLiteral("last_file")));
    return report;
}

} // namespace Wallpaper
