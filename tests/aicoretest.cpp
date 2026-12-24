// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
//
// End-to-end chat test against the real GXDE AI Core.
//
// gxde-ai-core runs with HOME (and so its accounts, sessions and file-backed
// key store) in a temporary directory and talks to tests/api/fake_openai.py.
// Covered: account save/activate over ACP, tool approval, MCP servers handed
// to the session, session reuse vs. rebuild with a replayed history, the
// approval modes, cancelling a turn that waits for approval, the model's
// reasoning arriving apart from the answer, conversations answering with
// the account and model they picked and titles summarized on the side.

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

#include <functional>

#include "aicore.h"
#include "chatclient.h"
#include "chattitler.h"
#include "config.h"

namespace {

QTextStream out(stdout);

struct Step
{
    QString name;
    QString conversation;
    QVector<ChatMessage> history;
    QString mode = QStringLiteral("default");
    bool cancelOnPermission = false;
    /* text is the whole streamed answer; return an error or an empty string */
    std::function<QString(const QString &text, int permissions)> check;
    /* accountId "other" stands for the second account */
    ChatProvider provider = {};
    /* runs right after the turn was sent */
    std::function<void()> alongside = {};
    bool expectInterrupted = false;
    bool retry = false;
    /* leaves the request unanswered and switches to yolo instead */
    std::function<void()> switchOnPermission = {};
};

struct TitleCase
{
    QString name;
    QString question;
    ChatProvider provider;
    /* empty: no title may come back */
    QString expected;
};

ChatMessage user(const QString &text)
{
    return ChatMessage{ QStringLiteral("user"), text };
}

ChatMessage assistant(const QString &text)
{
    return ChatMessage{ QStringLiteral("assistant"), text };
}

int usersIn(const QString &text)
{
    const QRegularExpressionMatch match =
        QRegularExpression(QStringLiteral("users=(\\d+)")).match(text);
    return match.hasMatch() ? match.captured(1).toInt() : -1;
}

} // namespace

int main(int argc, char *argv[])
{
    QTemporaryDir home;
    if (!home.isValid()) {
        out << "FAIL cannot create a temporary HOME\n";
        return 1;
    }
    /* isolate everything gxde-ai-core and the app would write */
    qputenv("HOME", home.path().toUtf8());
    qunsetenv("GXDE_AI_CORE_HOME");
    qputenv("GEMINI_FORCE_FILE_STORAGE", "true");
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());

    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GXDE"));
    app.setApplicationName(QStringLiteral("gxde-ai-see"));
    Config::instance()->init();

    if (AiCore::program().isEmpty()) {
        out << "SKIP gxde-ai-core is not installed\n";
        return 77;
    }

    const QString testsDir = QDir(QStringLiteral(TESTS_DIR)).absolutePath();
    QProcess server;
    server.start(QStringLiteral("python3"), { testsDir + QStringLiteral("/api/fake_openai.py") });
    int port = 0;
    QByteArray banner;
    while (port == 0 && server.waitForReadyRead(5000)) {
        banner += server.readAllStandardOutput();
        const QRegularExpressionMatch match =
            QRegularExpression(QStringLiteral("PORT (\\d+)")).match(QString::fromUtf8(banner));
        if (match.hasMatch()) {
            port = match.captured(1).toInt();
        }
    }
    if (port == 0) {
        out << "FAIL fake API did not start\n";
        return 1;
    }
    out << "fake API on port " << port << "\n";
    out.flush();

    Config::instance()->set(
        QStringLiteral("chat/mcpServers"),
        QStringLiteral("[{\"name\":\"test\",\"command\":\"python3\",\"args\":[\"%1/mcp/test_server.py\"]}]")
            .arg(testsDir));
    Config::instance()->sync();

    int exitCode = 0;
    auto finish = [&](bool ok, const QString &message) {
        out << (ok ? "PASS " : "FAIL ") << message << "\n";
        out.flush();
        if (!ok) {
            exitCode = 1;
        }
    };

    const QJsonObject other{
        { QStringLiteral("name"), QStringLiteral("other") },
        { QStringLiteral("providerId"), QStringLiteral("custom") },
        { QStringLiteral("protocol"), QStringLiteral("openai") },
        { QStringLiteral("baseUrl"), QStringLiteral("http://127.0.0.1:%1/v1").arg(port) },
        { QStringLiteral("models"),
          QJsonArray{ QJsonObject{ { QStringLiteral("id"), QStringLiteral("other-a") },
                                  { QStringLiteral("contextWindowSize"), 96000 },
                                  { QStringLiteral("reasoning"), QJsonObject{
                                      { QStringLiteral("efforts"), QJsonArray{ "medium", "high" } },
                                      { QStringLiteral("defaultEffort"), "medium" } } } },
                      QJsonObject{ { QStringLiteral("id"), QStringLiteral("other-b") } } } },
        { QStringLiteral("model"), QStringLiteral("other-a") },
    };
    QString otherId;

    const QJsonObject account{
        { QStringLiteral("name"), QStringLiteral("fake") },
        { QStringLiteral("providerId"), QStringLiteral("custom") },
        { QStringLiteral("protocol"), QStringLiteral("openai") },
        { QStringLiteral("baseUrl"), QStringLiteral("http://127.0.0.1:%1/v1").arg(port) },
        { QStringLiteral("models"), QJsonArray{ QJsonObject{ { QStringLiteral("id"),
                                                               QStringLiteral("fake-model") } } } },
        { QStringLiteral("model"), QStringLiteral("fake-model") },
    };

    ChatClient client;
    ChatTitler titler;
    QString alongsideTitle;
    /* reasoning of the running step, see ChatClient::thought */
    QString thoughts;
    QVector<QJsonArray> taskPlans;
    QVector<QJsonObject> childProgress;
    QString shellCommand, shellOutput;
    QVector<Step> steps;
    int stepsUsers = -1;
    int current = -1;
    int permissions = 0;
    int droppedPermissions = 0;
    std::function<void()> next;

    steps.append(Step{
        QStringLiteral("shell input and terminal output survive ACP and native signals"), QStringLiteral("shell-details"),
        { user(QStringLiteral("shell details")) }, QStringLiteral("yolo"), false,
        [&](const QString &, int) -> QString {
            return shellCommand.contains(QStringLiteral("printf")) &&
                   shellOutput.contains(QStringLiteral("first")) && shellOutput.contains(QStringLiteral("second")) &&
                   shellOutput.contains(QStringLiteral("stderr"))
                       ? QString() : QStringLiteral("missing shell command or output");
        } });
    steps.append(Step{
        QStringLiteral("socket termination retries and replaces partial text"), QStringLiteral("socket"),
        { user(QStringLiteral("socket retry")) }, QStringLiteral("default"), false,
        [](const QString &text, int) -> QString {
            return text == QStringLiteral("recovered attempts=2") ? QString() : text;
        } });
    steps.append(Step{
        QStringLiteral("exhausted stream retries preserve the session"), QStringLiteral("interrupted"),
        { user(QStringLiteral("interrupt after tool")) }, QStringLiteral("yolo"), false,
        [](const QString &, int) -> QString { return {}; }, {}, {}, true });
    steps.append(Step{
        QStringLiteral("manual retry resumes the failed request without replaying the user prompt"), QStringLiteral("interrupted"),
        { user(QStringLiteral("interrupt after tool")), assistant(QStringLiteral("incomplete")) },
        QStringLiteral("yolo"), false,
        [](const QString &text, int) -> QString {
            return text == QStringLiteral("recovered in place tools=1 users=1") ? QString() : text;
        }, {}, {}, false, true });
    steps.append(Step{
        QStringLiteral("continue retains completed tool context after interruption"), QStringLiteral("interrupted"),
        { user(QStringLiteral("interrupt after tool")), assistant(QStringLiteral("incomplete")),
          user(QStringLiteral("resume interrupted")) }, QStringLiteral("yolo"), false,
        [](const QString &text, int) -> QString {
            return text == QStringLiteral("retained tools=1") ? QString() : text;
        } });

    steps.append(Step{
        QStringLiteral("read-only subagents run concurrently and return both reports"), QStringLiteral("parallel-children"),
        { user(QStringLiteral("delegate read parallel")) }, QStringLiteral("yolo"), false,
        [&](const QString &text, int permissions) -> QString {
            return text == "read agent reports=2" && permissions == 0 && childProgress.size() >= 4
                ? QString() : QStringLiteral("parallel agents did not complete: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("cancelling the parent stops a child awaiting permission"), QStringLiteral("cancel-child"),
        { user(QStringLiteral("delegate test")) }, QStringLiteral("default"), true,
        [](const QString &, int) -> QString { return {}; } });
    for (const QString &agentMode : { QStringLiteral("default"), QStringLiteral("yolo") }) {
        steps.append(Step{
            QStringLiteral("subagent inherits custom provider and streams approved tools in ") + agentMode,
            QStringLiteral("child-") + agentMode, { user(QStringLiteral("delegate test")) }, agentMode, false,
            [&, agentMode](const QString &text, int permissions) -> QString {
                bool output = false;
                for (const QJsonObject &progress : childProgress)
                    for (const QJsonValue &item : progress["recentActivity"].toArray())
                        output = output || item.toObject()["output"].toString().contains("subagent-output");
                return text.contains("child successful model=fake-model") && childProgress.size() >= 3 && output &&
                    childProgress.constLast()["state"] == "completed" && permissions == (agentMode == "default" ? 1 : 0)
                    ? QString() : QStringLiteral("missing child progress, output or permission: ") + text;
            } });
    }
    steps.append(Step{
        QStringLiteral("task planning works for custom models and emits ACP plan updates"), QStringLiteral("tasks"),
        { user(QStringLiteral("task board")) }, QStringLiteral("yolo"), false,
        [&](const QString &text, int count) -> QString {
            return count == 0 && text == "task board complete" && taskPlans.size() == 2 &&
                taskPlans[0].size() == 3 && taskPlans[0][2].toObject()["_meta"].toObject()["gxde-ai-core/taskStatus"] == "blocked" &&
                taskPlans[1][2].toObject()["status"] == "completed"
                ? QString() : QStringLiteral("missing live task plan updates: ") + text;
        } });
    for (const QString &taskMode : { QStringLiteral("default"), QStringLiteral("plan") }) {
        steps.append(Step{
            QStringLiteral("task board works without approval in ") + taskMode, QStringLiteral("tasks-") + taskMode,
            { user(QStringLiteral("task board")) }, taskMode, false,
            [&](const QString &text, int count) -> QString {
                return count == 0 && text == "task board complete" && taskPlans.size() == 2
                    ? QString() : QStringLiteral("task planning denied or required approval: ") + text;
            } });
    }
    steps.append(Step{
        QStringLiteral("ask_user still asks for requirements in yolo mode"), QStringLiteral("yolo-questions"),
        { user(QStringLiteral("ask a question")) }, QStringLiteral("yolo"), false,
        [](const QString &text, int count) -> QString {
            return count == 1 && text.contains(QStringLiteral("小埃")) && text.contains("Yes")
                ? QString() : QStringLiteral("yolo skipped user questions: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("ask_user receives indexed answers"), QStringLiteral("questions"),
        { user(QStringLiteral("ask a question")) }, QStringLiteral("default"), false,
        [](const QString &text, int count) -> QString {
            return count == 1 && text.contains(QStringLiteral("小埃")) && text.contains(QStringLiteral("Yes"))
                       ? QString() : QStringLiteral("answers: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("mode and effort switch during a pending question"),
        QStringLiteral("live-settings"), { user(QStringLiteral("switch during question")) },
        QStringLiteral("default"), false,
        [&](const QString &text, int count) -> QString {
            return count == 1 && text == QStringLiteral("high") &&
                   QFile::exists(home.path() + QStringLiteral("/live_mode_marker"))
                       ? QString() : QStringLiteral("answer=%1 approvals=%2").arg(text).arg(count);
        }, { QStringLiteral("other"), QStringLiteral("other-a") } });
    qint64 contextUsed = 0, contextSize = 0;
    QObject::connect(&client, &ChatClient::contextUsage, [&](qint64 used, qint64 size) {
        contextUsed = used;
        contextSize = size;
    });
    steps.append(Step{
        QStringLiteral("usage reports the selected model's declared context window"),
        QStringLiteral("context"), { user(QStringLiteral("which context")) },
        QStringLiteral("default"), false,
        [&](const QString &, int) -> QString {
            return contextUsed == 3072 && contextSize == 96000
                       ? QString() : QStringLiteral("context %1 / %2").arg(contextUsed).arg(contextSize);
        }, { QStringLiteral("other"), QStringLiteral("other-a") } });
    QVector<ChatMessage> effortHistory;
    for (const QString &effort : { QStringLiteral("high"), QString() }) {
        const QString expected = effort.isEmpty() ? QStringLiteral("medium") : effort;
        effortHistory.append(user(QStringLiteral("which effort")));
        steps.append(Step{
            QStringLiteral("provider receives effort ") + expected, QStringLiteral("effort"),
            effortHistory, QStringLiteral("default"), false,
            [expected](const QString &text, int) -> QString {
                return text == expected ? QString() : QStringLiteral("effort: ") + text;
            }, { QStringLiteral("other"), QStringLiteral("other-a"), effort } });
        effortHistory.append(assistant(expected));
    }

    steps.append(Step{
        QStringLiteral("shell tool asks first, runs after approval"),
        QStringLiteral("c1"),
        { user(QStringLiteral("please use the shell")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int permissions) -> QString {
            if (permissions != 1) {
                return QStringLiteral("expected 1 permission request, got %1").arg(permissions);
            }
            if (!QFile::exists(home.path() + QStringLiteral("/touched_by_aicoretest"))) {
                return QStringLiteral("the approved command did not run");
            }
            return text.contains(QStringLiteral("完成")) ? QString()
                                                          : QStringLiteral("answer: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("next turn reuses the session"),
        QStringLiteral("c1"),
        { user(QStringLiteral("please use the shell")), assistant(QStringLiteral("完成：")),
          user(QStringLiteral("plain question")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            stepsUsers = usersIn(text);
            if (stepsUsers < 2 || !text.contains(QStringLiteral("replay=no"))) {
                return QStringLiteral("answer: ") + text;
            }
            return QString();
        } });
    steps.append(Step{
        QStringLiteral("edited history rebuilds the session with a replay"),
        QStringLiteral("c1"),
        { user(QStringLiteral("please use the shell")), assistant(QStringLiteral("完成：")),
          user(QStringLiteral("edited question")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            const int users = usersIn(text);
            if (!text.contains(QStringLiteral("replay=yes")) || users < 1 || users >= stepsUsers) {
                return QStringLiteral("answer: %1 (previous users=%2)").arg(text).arg(stepsUsers);
            }
            return QString();
        } });
    steps.append(Step{
        QStringLiteral("configured MCP server reaches the session"),
        QStringLiteral("c2"),
        { user(QStringLiteral("call the mcp echo tool")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            return text.contains(QStringLiteral("echo: hello")) ? QString()
                                                                 : QStringLiteral("answer: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("yolo mode runs tools without asking"),
        QStringLiteral("c3"),
        { user(QStringLiteral("shell again")) },
        QStringLiteral("yolo"),
        false,
        [&](const QString &text, int permissions) -> QString {
            if (permissions != 0) {
                return QStringLiteral("asked %1 times in yolo mode").arg(permissions);
            }
            return text.contains(QStringLiteral("完成")) ? QString()
                                                          : QStringLiteral("answer: ") + text;
        } });
    for (const bool forgotten : { false, true }) {
        Step step{
            forgotten ? QStringLiteral("switching to yolo reaches a running turn whose session was reset")
                      : QStringLiteral("switching to yolo settles the pending approval"),
            forgotten ? QStringLiteral("switch-reset") : QStringLiteral("switch-pending"),
            { user(QStringLiteral("shell while switching")) },
            QStringLiteral("default"),
            false,
            [&](const QString &text, int permissions) -> QString {
                if (permissions != 1 || droppedPermissions != 1) {
                    return QStringLiteral("asked %1 times, dropped %2").arg(permissions).arg(droppedPermissions);
                }
                return text.contains(QStringLiteral("完成")) ? QString()
                                                              : QStringLiteral("answer: ") + text;
            } };
        step.switchOnPermission = [&, forgotten]() {
            /* an account change does the same in the middle of a turn */
            if (forgotten) client.resetSessions();
            client.setMode(QStringLiteral("yolo"));
            QTimer::singleShot(10000, &app, [&, at = current]() {
                if (current == at) client.cancel(), finish(false, steps.at(at).name + QStringLiteral(": still waiting")), next();
            });
        };
        steps.append(step);
    }
    steps.append(Step{
        QStringLiteral("cancelling while approval is pending"),
        QStringLiteral("c4"),
        { user(QStringLiteral("shell then cancel")) },
        QStringLiteral("default"),
        true,
        {} });
    steps.append(Step{
        QStringLiteral("conversation keeps working after a cancel"),
        QStringLiteral("c4"),
        { user(QStringLiteral("shell then cancel")), assistant(QString()),
          user(QStringLiteral("plain after cancel")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            return text.contains(QStringLiteral("replay=")) ? QString()
                                                            : QStringLiteral("answer: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("cancelling a tool to continue later"),
        QStringLiteral("c4-resume"),
        { user(QStringLiteral("shell then resume")) },
        QStringLiteral("default"),
        true,
        {} });
    steps.append(Step{
        QStringLiteral("the message after a cancel continues the same session"),
        QStringLiteral("c4-resume"),
        { user(QStringLiteral("shell then resume")), assistant(QString()),
          user(QStringLiteral("resume interrupted")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            /* an older AI Core gets a rebuilt session without the tool round */
            const QString expected = AiCore::instance()->resumesInterrupted()
                ? QStringLiteral("retained tools=1") : QStringLiteral("retained tools=0");
            return text == expected ? QString() : QStringLiteral("answer: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("reasoning streams as thoughts, apart from the answer"),
        QStringLiteral("c5"),
        { user(QStringLiteral("think first")) },
        QStringLiteral("default"),
        false,
        [&](const QString &answer, int) -> QString {
            if (!thoughts.contains(QStringLiteral("先想一想"))) {
                return QStringLiteral("thoughts: ") + thoughts;
            }
            return answer.trimmed() == QStringLiteral("想好了") ? QString()
                                                                : QStringLiteral("answer: ") + answer;
        } });

    steps.append(Step{
        QStringLiteral("a conversation answers with the account it picked"),
        QStringLiteral("c6"),
        { user(QStringLiteral("which model")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            return text.contains(QStringLiteral("model=other-a")) ? QString()
                                                                  : QStringLiteral("answer: ") + text;
        },
        { QStringLiteral("other"), QStringLiteral("other-a") } });
    steps.append(Step{
        QStringLiteral("picking another model keeps the session"),
        QStringLiteral("c6"),
        { user(QStringLiteral("which model")), assistant(QStringLiteral("model=other-a")),
          user(QStringLiteral("which model now")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            return text.contains(QStringLiteral("model=other-b")) &&
                           text.contains(QStringLiteral("replay=no"))
                       ? QString()
                       : QStringLiteral("answer: ") + text;
        },
        { QStringLiteral("other"), QStringLiteral("other-b") } });
    steps.append(Step{
        QStringLiteral("other conversations stay on the default account"),
        QStringLiteral("c7"),
        { user(QStringLiteral("which model")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            return text.contains(QStringLiteral("model=fake-model")) ? QString()
                                                                     : QStringLiteral("answer: ") + text;
        } });
    steps.append(Step{
        QStringLiteral("a title being made leaves the running turn alone"),
        QStringLiteral("c8"),
        { user(QStringLiteral("which model")) },
        QStringLiteral("default"),
        false,
        [&](const QString &text, int) -> QString {
            return text.contains(QStringLiteral("model=fake-model")) &&
                           !text.contains(QStringLiteral("的对话"))
                       ? QString()
                       : QStringLiteral("answer: ") + text;
        },
        {},
        [&]() {
            titler.summarize(QStringLiteral("hello"), QStringLiteral("hi"), {},
                             [&](const QJsonValue &title, const QString &error) {
                                 alongsideTitle = title.toString() + error;
                             });
        } });

    const QVector<TitleCase> titleCases{
        { QStringLiteral("the title comes back clean"), QStringLiteral("hello"), {},
          QStringLiteral("fake-model 的对话") },
        { QStringLiteral("the title uses the conversation's account"), QStringLiteral("hello"),
          { QStringLiteral("other"), QStringLiteral("other-b") },
          QStringLiteral("other-b 的对话") },
        { QStringLiteral("a title request that calls a tool is abandoned"),
          QStringLiteral("use a tool"), {}, QString() },
    };
    std::function<void(int)> nextTitle = [&](int at) {
        if (at >= titleCases.size()) {
            finish(alongsideTitle == QStringLiteral("fake-model 的对话"),
                   QStringLiteral("the title made alongside a turn: ") + alongsideTitle);
            finish(!QFile::exists(home.path() + QStringLiteral("/touched_by_title")),
                   QStringLiteral("a title request runs no commands"));
            app.quit();
            return;
        }
        const TitleCase &item = titleCases.at(at);
        out << "step " << item.name << "\n";
        out.flush();
        ChatProvider provider = item.provider;
        if (provider.accountId == QStringLiteral("other")) {
            provider.accountId = otherId;
        }
        titler.summarize(item.question, QStringLiteral("an answer"), provider,
                         [&, at](const QJsonValue &title, const QString &error) {
                             const TitleCase &done = titleCases.at(at);
                             finish(title.toString() == done.expected,
                                    QStringLiteral("%1: title=%2 error=%3")
                                        .arg(done.name, title.toString(), error));
                             nextTitle(at + 1);
                         });
    };

    QString text;

    QString streamId, checkpointText;
    QObject::connect(&client, &ChatClient::streamState, [&](const QString &id, const QString &phase) {
        if (phase == QStringLiteral("start")) {
            streamId = id;
            checkpointText = text;
        } else if (phase == QStringLiteral("retry") && id == streamId) {
            text = checkpointText;
        }
    });
    QObject::connect(&client, &ChatClient::permissionDropped, [&](const QString &) { ++droppedPermissions; });
    QObject::connect(&client, &ChatClient::plan, [&](const QJsonArray &entries) { taskPlans.append(entries); });
    QObject::connect(&client, &ChatClient::delta, [&](const QString &chunk) { text += chunk; });
    QObject::connect(&client, &ChatClient::thought,
                     [&](const QString &chunk) { thoughts += chunk; });
    QObject::connect(&client, &ChatClient::toolCall,
                     [&](const QString &, const QString &title, const QString &kind,
                         const QString &status, const QJsonValue &content, const QJsonValue &rawInput) {
                         out << "  tool " << title << " " << status << "\n";
                         for (const QJsonValue &item : content.toArray()) {
                             const auto progress = item.toObject()["_meta"].toObject()["gxde-ai-core/subagent"].toObject();
                             if (!progress.isEmpty()) childProgress.append(progress);
                         }
                         if (kind != QStringLiteral("execute")) return;
                         const QString command = rawInput.toObject().value(QStringLiteral("command")).toString();
                         if (!command.isEmpty()) shellCommand = command;
                         for (const QJsonValue &item : content.toArray()) {
                             const QJsonObject block = item.toObject().value(QStringLiteral("content")).toObject();
                             if (block.value(QStringLiteral("type")).toString() == QStringLiteral("text"))
                                 shellOutput += block.value(QStringLiteral("text")).toString();
                         }
                     });
    QObject::connect(&client, &ChatClient::permissionRequested,
                     [&](const QString &key, const AiCorePermission &request) {
                         ++permissions;
                         out << "  permission for "
                             << request.toolCall.value(QStringLiteral("title")).toString() << "\n";
                         const Step &step = steps.at(current);
                         if (step.switchOnPermission) {
                             step.switchOnPermission();
                             return;
                         }
                         if (step.cancelOnPermission) {
                             client.cancel();
                             /* nothing may come back for the cancelled turn */
                             QTimer::singleShot(1500, &app, [&, at = current, name = step.name]() {
                                 if (current != at) {
                                     return;
                                 }
                                 finish(!client.busy(), name);
                                 next();
                             });
                             return;
                         }
                         if (!request.questions.isEmpty() && step.conversation == QStringLiteral("live-settings")) {
                             client.setMode(QStringLiteral("yolo"));
                             client.setEffort(step.conversation, QStringLiteral("high"));
                             client.answerPermission(key, QStringLiteral("ask_user/submit"),
                                                     { { QStringLiteral("0"), QStringLiteral("go") } });
                             return;
                         }
                         if (request.questions.size() == 2) {
                             client.answerPermission(key, QStringLiteral("ask_user/submit"),
                                 { { QStringLiteral("0"), QStringLiteral("小埃") },
                                   { QStringLiteral("1"), QStringLiteral("Yes") } });
                             return;
                         }
                         for (const QJsonObject &option : request.options) {
                             if (option.value(QStringLiteral("kind")).toString() ==
                                 QStringLiteral("allow_once")) {
                                 client.answerPermission(
                                     key, option.value(QStringLiteral("optionId")).toString());
                                 return;
                             }
                         }
                         client.answerPermission(key, QString());
                     });
    QObject::connect(&client, &ChatClient::finished, [&](const QString &stopReason) {
        const Step &step = steps.at(current);
        if (step.cancelOnPermission || step.expectInterrupted) {
            finish(false, step.name + QStringLiteral(": turn finished (%1)").arg(stopReason));
            next();
            return;
        }
        const QString problem = step.check(text, permissions);
        finish(problem.isEmpty(),
               problem.isEmpty() ? step.name : step.name + QStringLiteral(": ") + problem);
        next();
    });
    QObject::connect(&client, &ChatClient::failed, [&](const QString &error) {
        const Step &step = steps.at(current);
        const bool expected = step.expectInterrupted && error == AiCore::friendlyError(
            QStringLiteral("Provider stream ended before a completion marker. Please retry."));
        finish(expected, step.name + (expected ? QString() : QStringLiteral(": failed: ") + error));
        next();
    });

    next = [&]() {
        ++current;
        if (current >= steps.size()) {
            nextTitle(0);
            return;
        }
        const Step &step = steps.at(current);
        text.clear();
        shellCommand.clear();
        shellOutput.clear();
        thoughts.clear();
        taskPlans.clear();
        childProgress.clear();
        permissions = 0;
        droppedPermissions = 0;
        out << "step " << step.name << "\n";
        out.flush();
        client.setMode(step.mode);
        ChatProvider provider = step.provider;
        if (provider.accountId == QStringLiteral("other")) {
            provider.accountId = otherId;
        }
        if (step.retry) client.retry(step.conversation, step.history.size());
        else client.send(step.conversation, step.history, provider);
        if (step.alongside) {
            step.alongside();
        }
    };

    AiCore::instance()->saveAccount(
        account, QStringLiteral("sk-test"), [&](const QJsonValue &saved, const QString &error) {
            if (!error.isEmpty()) {
                finish(false, QStringLiteral("save account: ") + error);
                app.quit();
                return;
            }
            const QString id = saved.toObject()
                                   .value(QStringLiteral("account"))
                                   .toObject()
                                   .value(QStringLiteral("id"))
                                   .toString();
            AiCore::instance()->activateAccount(
                id, QString(), [&](const QJsonValue &, const QString &activateError) {
                    finish(activateError.isEmpty(),
                           QStringLiteral("account saved and activated over ACP ") + activateError);
                    if (!activateError.isEmpty()) {
                        app.quit();
                        return;
                    }
                    /* a second account, not the default, for conversations to pick */
                    AiCore::instance()->saveAccount(
                        other, QStringLiteral("sk-other"),
                        [&](const QJsonValue &savedOther, const QString &otherError) {
                            otherId = savedOther.toObject()
                                          .value(QStringLiteral("account"))
                                          .toObject()
                                          .value(QStringLiteral("id"))
                                          .toString();
                            finish(otherError.isEmpty(),
                                   QStringLiteral("second account saved ") + otherError);
                            if (!otherError.isEmpty()) {
                                app.quit();
                                return;
                            }
                            next();
                        });
                });
        });

    QTimer::singleShot(180000, &app, [&]() {
        finish(false, QStringLiteral("timeout"));
        app.quit();
    });

    app.exec();
    AiCore::instance()->stop();
    server.kill();
    server.waitForFinished(1000);
    return exitCode;
}
