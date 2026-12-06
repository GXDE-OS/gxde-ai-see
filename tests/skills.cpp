// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Real native skill manager + ACP Core, using only temporary files and settings.
#include "chat/aicore.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <functional>

class SkillBridge : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE void skills(int id, const QString &action, const QJsonObject &arguments) {
        AiCore::instance()->call("gxde-ai-core/skills/" + action, arguments,
            [this, id](const QJsonValue &result, const QString &error) { emit replied(id, result.toVariant(), error); });
    }
signals:
    void replied(int id, const QVariant &result, const QString &error);
};

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("GEMINI_CLI_HOME", home.path().toUtf8());
    qputenv("GEMINI_FORCE_FILE_STORAGE", "true");
    qunsetenv("GXDE_AI_CORE_HOME");
    qputenv("XDG_DATA_DIRS", (home.path() + "/no-bundled-skills").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QApplication app(argc, argv);
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &message) { QTextStream(stderr) << message << Qt::endl; });
    if (AiCore::program().isEmpty()) return 77;
    auto require = [](bool ok, const QString &error) { if (!ok) { QTextStream(stderr) << "FAIL " << error << Qt::endl; qFatal("Skill settings test failed"); } };
    const QString source = home.path() + "/source skill";
    QDir().mkpath(source);
    QFile skill(source + "/SKILL.md");
    require(skill.open(QIODevice::WriteOnly), "Cannot write fixture");
    skill.write("---\nname: ui-test-skill\ndescription: Native UI test\n---\nUse this test workflow."); skill.close();
    const QString workspace = home.path() + "/workspace";
    QDir().mkpath(workspace);
    SkillBridge bridge;
    QQmlEngine engine;
    QQuickWindow host;
    host.resize(660, 560);
    host.setColor(Qt::white);
    host.show();
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(TESTS_DIR "/../src/qml/ChatSkillsPanel.qml")));
    require(!component.isError(), component.errorString());
    auto allocate = engine.evaluate("(function() { let id = -200; return function() { return --id; }; })()");
    QObject *dialog = component.createWithInitialProperties({{"bridge", QVariant::fromValue(static_cast<QObject *>(&bridge))}, {"allocateId", QVariant::fromValue(allocate)}, {"workspace", workspace}, {"dialogParent", QVariant::fromValue(static_cast<QObject *>(&host))}});
    require(dialog, component.errorString());
    auto *surface = qobject_cast<QQuickItem *>(dialog);
    require(surface && !qobject_cast<QQuickWindow *>(dialog), "Skill manager must be embedded content");
    surface->setParentItem(host.contentItem());
    require(surface->window() == &host, "Skill panel created an independent window");
    auto wait = [&](const std::function<bool()> &ready, const QString &label) {
        QEventLoop loop;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] { if (ready()) loop.quit(); });
        timer.start(10);
        QTimer::singleShot(30000, &loop, &QEventLoop::quit);
        loop.exec();

        require(ready(), label);
    };
    std::function<QObject *(QQuickItem *, const QString &)> findItem = [&](QQuickItem *item, const QString &name) -> QObject * {
        if (item->objectName() == name) return item;
        for (auto *child : item->childItems()) if (auto *found = findItem(child, name)) return found;
        return nullptr;
    };
    QObject *panel = nullptr;
    wait([&] { panel = findItem(host.contentItem(), "skillSettings"); return panel && !panel->property("busy").toBool(); }, "Skills page failed to load");
    auto *window = &host;
    require(dialog->metaObject()->indexOfProperty("standardButtons") < 0, "Skill panel still has a dialog footer");
    auto *area = findItem(window->contentItem(), "skillListArea");
    require(area, "Skill list layout missing");
    const qreal initialHeight = area->property("height").toReal();
    window->setHeight(window->height() + 60);
    wait([&] { return area->property("height").toReal() >= initialHeight + 50; }, "Embedded skill list did not expand with its host");
    auto object = engine.newQObject(panel);
    auto records = [&] { return object.property("records"); };
    require(records().property("length").toInt() == 0, "Fixture should have no registered Skills");
    auto registerSkill = [&] {
        object.property("edit").callWithInstance(object);
        auto *input = panel->findChild<QObject *>("skillSource");
        auto *button = panel->findChild<QObject *>("installSkill");
        require(input && button, "Registration dialog missing");
        input->setProperty("text", source);
        QMetaObject::invokeMethod(button, "clicked");
        wait([&] { return !panel->property("busy").toBool() && records().property("length").toInt() == 1; }, "Registration did not finish");
        require(panel->property("status").toString().isEmpty(), panel->property("status").toString());
    };
    registerSkill();
    const QString globalPath = records().property(0).property("location").toString();
    require(QFile::exists(globalPath), "Global Skill was not installed");
    object.property("setEnabled").callWithInstance(object, {records().property(0), QJSValue(false)});
    wait([&] { return !panel->property("busy").toBool() && !records().property(0).property("enabled").toBool(); }, "Disable did not persist");
    panel->setProperty("scope", "workspace");
    object.property("reload").callWithInstance(object);
    wait([&] { return !panel->property("busy").toBool(); }, "Workspace list failed");
    require(records().property("length").toInt() == 0, "Global records leaked into workspace registration list");
    registerSkill();
    require(records().property(0).property("location").toString().startsWith(workspace + "/"), "Installed into wrong workspace");
    object.property("confirmRemove").callWithInstance(object, {records().property(0)});
    require(records().property("length").toInt() == 1, "Removed without confirmation");
    auto *confirmation = panel->findChild<QObject *>("removeSkillDialog");
    require(confirmation, "Removal confirmation missing");
    auto prompt = engine.newQObject(confirmation);
    auto *button = prompt.property("standardButton").callWithInstance(prompt, {QJSValue(int(QDialogButtonBox::Discard))}).toQObject();
    require(button, "Removal button missing");
    QMetaObject::invokeMethod(button, "clicked");
    wait([&] { return !panel->property("busy").toBool() && records().property("length").toInt() == 0; }, "Removal did not finish");
    require(QFile::exists(globalPath) && QFile::exists(source + "/SKILL.md"), "Removal touched global or source files");
    panel->setProperty("scope", "user");
    object.property("reload").callWithInstance(object);
    wait([&] { return !panel->property("busy").toBool(); }, "Final reload failed");
    if (qEnvironmentVariableIsSet("GXDE_SKILLS_SCREENSHOT")) {
        QCoreApplication::processEvents();
        host.grabWindow().save(qEnvironmentVariable("GXDE_SKILLS_SCREENSHOT"));
    }
    delete dialog;
    AiCore::instance()->stop();
    QTextStream(stdout) << "PASS embedded GXTK7 skill panel, real ACP registration, enable/disable, workspace isolation and confirmed removal\n";
}
#include "skills.moc"
