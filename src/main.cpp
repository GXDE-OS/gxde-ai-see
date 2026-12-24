// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

#include <DApplication>
#include <QByteArray>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QLocale>
#include <QQuickStyle>
#include <QStandardPaths>
#include "translation_loader/translation_loader.h"
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

#include "app.h"
#include "ui/aboutdialog.h"

DWIDGET_USE_NAMESPACE

namespace {

class Application : public DApplication
{
public:
    using DApplication::DApplication;

protected:
    void handleAboutAction() override
    {
        showAboutDialog(activeWindow(),
                        QCoreApplication::translate(
                            "WebChatWindow", "GXDE 桌面的 AI 助手：传送门、内容工厂、待办与对话。"));
    }
};

} // namespace

int main(int argc, char *argv[])
{
    if (qgetenv("DDE_CURRENT_COMPOSITOR") == "flakewm" &&
        qEnvironmentVariableIsEmpty("QT_IM_MODULE") &&
        qEnvironmentVariableIsEmpty("QT_IM_MODULES")) {
        qputenv("QT_IM_MODULES", "fcitx;wayland");
    }

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    /* The page renders streamed replies again and again.  On a machine with
     * plenty of memory V8 lets hundreds of megabytes of the leftovers pile up;
     * this makes it collect them early. */
    QByteArray chromiumFlags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    if (!chromiumFlags.contains("--js-flags")) {
        chromiumFlags += " --js-flags=--optimize-for-size";
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", chromiumFlags.trimmed());
    }
    QtWebEngineQuick::initialize();
    Application app(argc, argv);
    app.setOrganizationName(QStringLiteral("GXDE"));
    app.setApplicationName(QStringLiteral("gxde-ai-see"));
    app.setApplicationDisplayName(QStringLiteral("GXDE 小埃同学"));
    app.setApplicationVersion(QStringLiteral("1.0.8~beta3"));
    QIcon appIcon = QIcon::fromTheme(QStringLiteral("gxde-ai-see"));
    if (appIcon.isNull()) {
        appIcon = QIcon(QStringLiteral("/usr/share/icons/hicolor/256x256/apps/gxde-ai-see.png"));
    }
    app.setWindowIcon(appIcon);
    app.setQuitOnLastWindowClosed(false);

    /* the portal panel is Qt Quick with the GXTK7 look; custom styles are
     * named by their module URI */
    QQuickStyle::setStyle(QStringLiteral("QtQuick.Controls.Gxde"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));

    gxde::see::TranslationLoader translator(QStringLiteral(":/translations/translation.conf"),
                                            gxde::see::LanguageType::kEnUs);
    app.installTranslator(&translator);
    app.setApplicationDisplayName(QCoreApplication::translate("main", "GXDE 小埃同学"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("GXDE 小埃同学"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption daemonOption(QStringLiteral("daemon"),
                                    QStringLiteral("后台常驻，需要时再显示面板"));
    QCommandLineOption showOption(QStringLiteral("show"),
                                  QStringLiteral("启动后立即显示传送门面板"));
    QCommandLineOption todoOption(QStringLiteral("todo"),
                                  QStringLiteral("打开待办窗口"));
    QCommandLineOption chatOption(QStringLiteral("chat"),
                                  QStringLiteral("打开小埃同学对话窗口"));
    parser.addOption(daemonOption);
    parser.addOption(showOption);
    parser.addOption(todoOption);
    parser.addOption(chatOption);
    parser.process(app);

    App gxde;
    if (!gxde.init(parser.isSet(daemonOption), parser.isSet(showOption),
                          parser.isSet(todoOption), parser.isSet(chatOption))) {
        return 0;
    }

    return app.exec();
}
