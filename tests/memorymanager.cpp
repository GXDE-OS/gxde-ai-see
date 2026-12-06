// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#include "chat/memorymanager.h"
#include "chat/memorycontext.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonObject>
#include <QImage>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QTimer>
#include <QTextStream>
#include <functional>
#include <pwd.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QApplication app(argc, argv);
    MemoryManager manager;
    int next = 0;
    auto call = [&](const QString &workspace, const QJsonObject &args, bool failure = false) {
        QEventLoop loop;
        QJsonObject result;
        QString error;
        const int id = ++next;
        auto connection = QObject::connect(&manager, &MemoryManager::replied, &loop,
            [&](int replyId, const QJsonObject &value, const QString &message) {
                if (replyId != id) return;
                result = value; error = message; loop.quit();
            });
        manager.request(id, workspace, args);
        QTimer::singleShot(35000, &loop, &QEventLoop::quit);
        loop.exec();
        QObject::disconnect(connection);
        if ((error.isEmpty() && failure) || (!error.isEmpty() && !failure)) qFatal("Memory request failed: %s", qPrintable(error));
        return result;
    };
    auto require = [](bool ok, const char *message) {
        if (!ok) { QTextStream(stderr) << "FAIL " << message << Qt::endl; qFatal("%s", message); }
    };
    const auto revision = MemoryContext::revision();
    const auto added = call({}, {{"action", "add"}, {"scope", "global"}, {"content", "记住：使用中文，保留 Java 实现。"}, {"created_by", "user"}});
    const QString id = added.value("added_id").toString();
    require(!id.isEmpty() && id != "0", "missing id");
    const auto before = call({}, {{"action", "dump"}, {"scope", "global"}}).value("records").toArray().first().toObject();
    const auto updated = call({}, {{"action", "update"}, {"scope", "global"}, {"id", id}, {"content", "记住：桌面控件使用 GXTK7。"}});
    require(updated.value("updated").toBool(), "update failed");
    const auto records = call({}, {{"action", "search"}, {"scope", "global"}, {"keyword", "GXTK7"}}).value("records").toArray();
    require(records.size() == 1, "search index was not updated");
    require(records.first().toObject().value("creation_time") == before.value("creation_time"), "creation time changed");
    require(records.first().toObject().value("created_by").toString() == QString::fromLocal8Bit(getpwuid(getuid())->pw_name), "human creator must be the OS username");
    require(MemoryContext::revision() == revision + 2, "manual changes must refresh the next turn");
    const QString workspace = home.path() + "/工作区 with spaces";
    call(workspace, {{"action", "add"}, {"scope", "project"}, {"content", "项目约定"}});
    require(call({}, {{"action", "workspaces"}}).value("workspaces").toArray().size() == 1, "workspace list missing");
    require(call(home.path() + "/other", {{"action", "dump"}, {"scope", "project"}}).value("records").toArray().isEmpty(), "workspace leak");
    call({}, {{"action", "dump"}, {"scope", "project"}}, true);

    QQmlEngine engine;
    QQuickWindow host;
    host.resize(660, 560);
    host.setColor(Qt::white);
    host.show();
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(TESTS_DIR "/../src/qml/ChatMemoryPanel.qml")));
    if (component.isError()) qFatal("%s", qPrintable(component.errorString()));
    auto allocate = engine.evaluate("(function() { let id = -100; return function() { return --id; }; })()");
    QObject *dialog = component.createWithInitialProperties({{"manager", QVariant::fromValue(static_cast<QObject *>(&manager))}, {"allocateId", QVariant::fromValue(allocate)}, {"dialogParent", QVariant::fromValue(static_cast<QObject *>(&host))}});
    if (!dialog) qFatal("%s", qPrintable(component.errorString()));
    auto *surface = qobject_cast<QQuickItem *>(dialog);
    require(surface && !qobject_cast<QQuickWindow *>(dialog), "Memory manager must be embedded content");
    surface->setParentItem(host.contentItem());
    require(surface->window() == &host && dialog->metaObject()->indexOfProperty("standardButtons") < 0, "Memory panel created a dialog window");
    auto wait = [&](const std::function<bool()> &ready) {
        QEventLoop loop;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] { if (ready()) loop.quit(); });
        timer.start(10);
        QTimer::singleShot(35000, &loop, &QEventLoop::quit);
        loop.exec();
        if (!ready()) QTextStream(stderr) << "busy=" << dialog->property("busy").toBool() << " error=" << dialog->property("errorText").toString() << " records=" << engine.newQObject(dialog).property("records").property("length").toInt() << Qt::endl;
        require(ready(), "QML memory panel did not finish loading");
    };
    wait([&] { return !dialog->property("busy").toBool(); });
    std::function<QQuickItem *(QQuickItem *)> findArea = [&](QQuickItem *item) -> QQuickItem * {
        if (item->objectName() == "memoryListArea") return item;
        for (auto *child : item->childItems()) if (auto *area = findArea(child)) return area;
        return nullptr;
    };
    auto *area = findArea(surface);
    require(area, "Memory list area missing");
    const qreal initialHeight = area->height();
    host.setHeight(host.height() + 60);
    wait([&] { return area->height() >= initialHeight + 50; });
    auto object = engine.newQObject(dialog);
    require(object.property("records").property("length").toInt() == 1, "QML did not load records");
    object.property("edit").callWithInstance(object, {QJSValue(QJSValue::NullValue)});
    auto *content = dialog->findChild<QObject *>("memoryContent");
    auto *save = dialog->findChild<QObject *>("saveMemory");
    require(content && save, "GXTK7 editor missing");
    content->setProperty("text", "界面新增的记忆");
    QMetaObject::invokeMethod(save, "clicked");
    wait([&] { return !dialog->property("busy").toBool() && object.property("records").property("length").toInt() == 2; });
    object.property("edit").callWithInstance(object, {object.property("records").property(0)});
    content = dialog->findChild<QObject *>("memoryContent");
    save = dialog->findChild<QObject *>("saveMemory");
    require(content && save, "edit dialog missing");
    content->setProperty("text", "界面编辑后的记忆");
    QMetaObject::invokeMethod(save, "clicked");
    wait([&] { return !dialog->property("busy").toBool() && object.property("records").property(0).property("content").toString() == "界面编辑后的记忆"; });
    if (qEnvironmentVariableIsSet("GXDE_MEMORY_SCREENSHOT")) host.grabWindow().save(qEnvironmentVariable("GXDE_MEMORY_SCREENSHOT"));
    object.property("confirmDelete").callWithInstance(object, {object.property("records").property(0)});
    require(object.property("records").property("length").toInt() == 2, "deleted without confirmation");
    auto *confirmation = dialog->findChild<QObject *>("memoryDeleteDialog");
    require(confirmation, "delete dialog missing");
    auto prompt = engine.newQObject(confirmation);
    auto *confirm = prompt.property("standardButton").callWithInstance(prompt, {QJSValue(int(QDialogButtonBox::Discard))}).toQObject();
    require(confirm, "GXTK7 delete confirmation missing");
    require(QMetaObject::invokeMethod(confirm, "clicked"), "cannot click delete confirmation");
    wait([&] { return !dialog->property("busy").toBool() && object.property("records").property("length").toInt() == 1; });
    delete dialog;
    require(!call({}, {{"action", "remove"}, {"scope", "global"}, {"id", id}}).value("removed").toBool(), "UI delete did not persist");
    qputenv("GXDE_AI_MEMORY_PROGRAM", "/missing-memory");
    call({}, {{"action", "dump"}, {"scope", "global"}}, true);
    QTextStream(stdout) << "PASS native MCP memory CRUD, metadata, search, namespaces, embedded GXTK7 panel/editor and missing ELF\n";
}
