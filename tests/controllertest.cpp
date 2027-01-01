// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Pure unit tests for gxde-ai-controller wallpaper helpers.
#include "controller/wallpaperutils.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTextStream>

static bool check(bool condition, const QString &message)
{
    if (!condition) QTextStream(stderr) << "FAIL " << message << Qt::endl;
    return condition;
}

static bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    return file.write(data) == data.size();
}

int main()
{
    bool ok = true;

    /* 1. Multi-workspace background-uris: split into entries, not one URI. */
    const QString multi = QStringLiteral(
        "['file:///home/dell/Pictures/Sexy/涩涩/21.09.19 原神 神里_14.png', "
        "'file:///usr/share/wallpapers/deepin/a.jpg', "
        "'file:///usr/share/wallpapers/deepin/b.jpg', "
        "'file:///usr/share/wallpapers/deepin/c.jpg']");
    const QStringList uris = Wallpaper::parseGsettingsStrings(multi);
    ok &= check(uris.size() == 4, "multi-workspace list should parse into 4 entries");
    ok &= check(uris.value(0) == QStringLiteral("file:///home/dell/Pictures/Sexy/涩涩/21.09.19 原神 神里_14.png"),
                "first entry keeps Chinese and spaces without trailing workspace entries");
    ok &= check(uris.value(3) == QStringLiteral("file:///usr/share/wallpapers/deepin/c.jpg"), "last entry parsed");

    /* 2. Single string and GVariant escapes. */
    ok &= check(Wallpaper::parseGsettingsStrings(QStringLiteral("'30'")).value(0) == QStringLiteral("30"),
                "single quoted value");
    ok &= check(Wallpaper::parseGsettingsStrings(QStringLiteral("['it\\'s a \\\\ test']")).value(0)
                    == QStringLiteral("it's a \\ test"),
                "escaped quote and backslash");
    ok &= check(Wallpaper::parseGsettingsStrings(QStringLiteral("@as []")).isEmpty(), "empty variant array");

    /* 3. URI decoding and fileExists. */
    QTemporaryDir temp;
    ok &= check(temp.isValid(), "temporary directory");
    const QString filePath = temp.path() + QStringLiteral("/原神 莱依拉_1.png");
    ok &= check(writeFile(filePath, "png"), "create test image");
    const QString encodedUri = QUrl::fromLocalFile(filePath).toEncoded();
    ok &= check(encodedUri.contains(QLatin1Char('%')), "URI is percent-encoded");
    const Wallpaper::Entry entry = Wallpaper::entryFromUri(encodedUri);
    ok &= check(entry.localPath == filePath, "percent-encoded URI decodes to local path");
    ok &= check(entry.fileExists, "fileExists is true after decoding");
    const Wallpaper::Entry rawEntry = Wallpaper::entryFromUri(QStringLiteral("file://") + filePath);
    ok &= check(rawEntry.localPath == filePath && rawEntry.fileExists,
                "raw URI with Chinese and spaces decodes and exists");
    const Wallpaper::Entry missing =
        Wallpaper::entryFromUri(QUrl::fromLocalFile(temp.path() + "/missing.png").toString());
    ok &= check(!missing.fileExists, "missing file reported as not existing");

    /* 4. GVariant array quoting round-trips (set_wallpaper preserves other workspaces). */
    const QStringList roundTrip{QStringLiteral("file:///it's here.png"), QStringLiteral("file:///b.png")};
    ok &= check(Wallpaper::parseGsettingsStrings(Wallpaper::gvariantStringArray(roundTrip)) == roundTrip,
                "GVariant array quoting round-trips");

    /* 5. Slideshow interval policy. */
    ok &= check(!Wallpaper::parseSlideshowPolicy(QString()).enabled, "empty policy is off");
    ok &= check(!Wallpaper::parseSlideshowPolicy(QStringLiteral("off")).enabled, "off policy is off");
    ok &= check(!Wallpaper::parseSlideshowPolicy(QStringLiteral("bogus")).enabled, "invalid policy is off");
    const Wallpaper::SlideshowPolicy thirty = Wallpaper::parseSlideshowPolicy(QStringLiteral("30"));
    ok &= check(thirty.enabled && thirty.intervalSeconds == 30, "numeric policy is enabled with interval");
    ok &= check(Wallpaper::parseSlideshowPolicy(QStringLiteral("login")).enabled, "login policy is enabled");
    ok &= check(Wallpaper::parseSlideshowPolicy(QStringLiteral("wakeup")).enabled, "wakeup policy is enabled");

    /* 6. slideshowReport: directory random slideshow (same shape as the dell data). */
    qputenv("XDG_CONFIG_HOME", temp.path().toUtf8());
    const QString configDir = Wallpaper::configDirectory();
    ok &= check(QDir().mkpath(configDir), "create config dir");
    ok &= check(writeFile(configDir + QStringLiteral("/slideshow.json"),
                          R"({"version":1,"source":"dir:/home/dell/Pictures/Sexy/涩涩","order":"random","lockFollow":false})"),
                "write slideshow.json");
    ok &= check(writeFile(configDir + QStringLiteral("/slideshow-state.json"),
                          R"({"version":1,"source":"dir:/home/dell/Pictures/Sexy/涩涩","order":"random","last_change":1798811465,"last_file":"/home/dell/Pictures/Sexy/涩涩/current.png","showed":["/a.png","/b.png"]})"),
                "write slideshow-state.json");
    ok &= check(writeFile(configDir + QStringLiteral("/folders.json"),
                          R"({"folders":["/home/dell/Pictures/Sexy/涩涩"],"version":1})"),
                "write folders.json");
    const QJsonObject report = Wallpaper::slideshowReport(QStringLiteral("30"));
    ok &= check(report.value("enabled").toBool(), "directory slideshow is enabled");
    ok &= check(report.value("mode").toString() == QStringLiteral("directory-random"), "directory random mode");
    ok &= check(report.value("source").toString() == QStringLiteral("dir:/home/dell/Pictures/Sexy/涩涩"),
                "slideshow source");
    ok &= check(report.value("sourceDirectory").toString() == QStringLiteral("/home/dell/Pictures/Sexy/涩涩"),
                "slideshow source directory");
    ok &= check(report.value("order").toString() == QStringLiteral("random"), "slideshow order");
    ok &= check(report.value("intervalSeconds").toInt() == 30, "slideshow interval seconds");
    ok &= check(report.value("showed").toArray().size() == 2, "slideshow played history");
    ok &= check(report.value("lastFile").toString() == QStringLiteral("/home/dell/Pictures/Sexy/涩涩/current.png"),
                "slideshow last file");
    ok &= check(report.value("folders").toArray().size() == 1, "configured folders");

    /* 7. Disabled slideshow reports the single-wallpaper mode. */
    ok &= check(Wallpaper::slideshowReport(QString()).value("mode").toString() == QStringLiteral("single"),
                "disabled slideshow reports single mode");

    /* 8. Category source reports the fixed-list mode with its paths. */
    ok &= check(writeFile(configDir + QStringLiteral("/categories.json"),
                          R"({"version":1,"categories":[{"name":"风景","paths":["/a.png","/b.png"]}]})"),
                "write categories.json");
    ok &= check(writeFile(configDir + QStringLiteral("/slideshow-state.json"),
                          R"({"version":1,"source":"category:风景","order":"sequential","last_change":1,"last_file":"/b.png","showed":[]})"),
                "write category state");
    const QJsonObject fixed = Wallpaper::slideshowReport(QStringLiteral("60"));
    ok &= check(fixed.value("mode").toString() == QStringLiteral("fixed-list"), "category source is fixed-list");
    ok &= check(fixed.value("category").toString() == QStringLiteral("风景"), "category name");
    ok &= check(fixed.value("categoryPaths").toArray().size() == 2, "category paths");
    ok &= check(fixed.value("order").toString() == QStringLiteral("sequential"), "fixed-list order");

    /* 9. Directory source with sequential order is a directory slideshow, not random. */
    QJsonObject state = Wallpaper::readJsonObject(configDir + QStringLiteral("/slideshow-state.json"));
    state.insert(QStringLiteral("source"), QStringLiteral("dir:/tmp/walls"));
    state.insert(QStringLiteral("order"), QStringLiteral("sequential"));
    ok &= check(writeFile(configDir + QStringLiteral("/slideshow-state.json"),
                          QJsonDocument(state).toJson(QJsonDocument::Compact)),
                "write sequential directory state");
    ok &= check(Wallpaper::slideshowReport(QStringLiteral("60")).value("mode").toString() == QStringLiteral("directory"),
                "sequential directory mode");

    QTextStream(stdout) << (ok ? "PASS controller: wallpaper parsing and slideshow semantics\n"
                               : "FAIL controller: wallpaper helpers\n");
    return ok ? 0 : 1;
}
