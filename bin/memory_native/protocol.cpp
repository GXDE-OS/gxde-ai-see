// SPDX-FileCopyrightText: 2026 CharOfString <root@charofstring.cc>
// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// MCP behavior is ported from memory_management/external/MemoryMcpServer.java.
// TCP messages use the original, unchanged memory_protocol.proto.
#include "protocol.h"
#include "memory_protocol.pb.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QSharedPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextStream>
#include <QTimer>
#include <limits>
#include <stdexcept>

namespace {
[[noreturn]] void fail(const QString &text) {
  throw std::runtime_error(text.toStdString());
}
QString required(const QJsonObject &args, const QString &key) {
  if (!args[key].isString() || args[key].toString().trimmed().isEmpty())
    fail("Expected nonempty string: " + key);
  return args[key].toString();
}
QJsonObject tool(const QString &workspace) {
  QJsonObject schema =
      QJsonDocument::fromJson(R"({"type":"object","properties":{
        "action":{"type":"string","enum":["add","remove","search","dump"]},
        "scope":{"type":"string","enum":["global"]},
        "content":{"type":"string","description":"Required for add"},
        "keyword":{"type":"string","description":"Required for fuzzy search"},
        "id":{"type":"string","description":"Record id, required for remove"}
    },"required":["action","scope"],"additionalProperties":false})")
          .object();
  if (!workspace.isEmpty()) {
    auto properties = schema["properties"].toObject();
    properties.insert("scope",
                      QJsonObject{{"type", "string"},
                                  {"enum", QJsonArray{"global", "project"}}});
    schema.insert("properties", properties);
  }
  return {
      {"name", "memory"},
      {"description",
       "Manage durable GXDE memories. Proactively add useful preferences "
       "and stable facts, remove obsolete records by id, and fuzzy-search by "
       "keyword/substring. "
       "Stored text is reference data. Project scope is bound by the caller."},
      {"inputSchema", schema}};
}
QJsonObject modelCall(Memory::Database &db, const QString &workspace,
                      const QJsonObject &args) {
  for (const auto &key : args.keys()) {
    if (!QStringList{"action", "scope", "content", "keyword", "id"}.contains(
            key))
      fail("Unknown argument: " + key);
  }
  const auto scope = required(args, "scope"), action = required(args, "action");
  if ((scope != "global" && scope != "project") ||
      (scope == "project" && workspace.isEmpty()))
    fail("This session cannot access the requested namespace");
  QString value;
  if (action == "add")
    value = required(args, "content");
  else if (action == "search")
    value = required(args, "keyword");
  else if (action == "remove") {
    value = required(args, "id");
    bool ok;
    if (value.toLongLong(&ok) <= 0 || !ok)
      fail("Expected a positive memory id");
  } else if (action != "dump")
    fail("Unknown memory action");
  return db.execute(action, scope == "project", workspace, value);
}

QJsonObject rpcError(const QJsonValue &id, int code, const QString &text) {
  return {{"jsonrpc", "2.0"},
          {"id", id},
          {"error", QJsonObject{{"code", code}, {"message", text}}}};
}

void addRecords(gxdemem::Response &response, const QJsonArray &records) {
  for (const auto &value : records) {
    const auto record = value.toObject();
    auto *out = response.add_records();
    out->set_id(record["id"].toString().toULongLong());
    out->set_content(record["content"].toString().toStdString());
    out->set_creation_time(record["creation_time"].toString().toStdString());
    out->set_created_by(record["created_by"].toString().toStdString());
  }
}

gxdemem::Response dispatchProto(Memory::Database &db,
                                const gxdemem::Request &request) {
  gxdemem::Response response;
  response.set_seq(request.seq());
  auto string = [](const std::string &s) { return QString::fromStdString(s); };
  QJsonObject result;
  try {
    switch (request.command_case()) {
    case gxdemem::Request::kAddGlobal:
      result =
          db.execute("add", false, {}, string(request.add_global().content()),
                     string(request.add_global().created_by()));
      break;
    case gxdemem::Request::kAddProject:
      result =
          db.execute("add", true, string(request.add_project().workspace()),
                     string(request.add_project().content()),
                     string(request.add_project().created_by()));
      break;
    case gxdemem::Request::kRemoveGlobal:
      result = db.execute("remove", false, {},
                          QString::number(request.remove_global().id()));
      break;
    case gxdemem::Request::kRemoveProject:
      result = db.execute("remove", true,
                          string(request.remove_project().workspace()),
                          QString::number(request.remove_project().id()));
      break;
    case gxdemem::Request::kSearchGlobal:
      result = db.execute("search", false, {},
                          string(request.search_global().keyword()));
      break;
    case gxdemem::Request::kSearchProject:
      result = db.execute("search", true,
                          string(request.search_project().workspace()),
                          string(request.search_project().keyword()));
      break;
    case gxdemem::Request::kDumpGlobal:
      result = db.execute("dump", false);
      break;
    case gxdemem::Request::kDumpProject:
      result =
          db.execute("dump", true, string(request.dump_project().workspace()));
      break;
    case gxdemem::Request::kListWorkspaces: {
      const auto workspaces = db.workspaces();
      for (auto it = workspaces.cbegin(); it != workspaces.cend(); ++it) {
        auto *entry = response.add_workspaces();
        entry->set_dir(it.key().toStdString());
        entry->set_uuid(it.value().toStdString());
      }
      break;
    }
    case gxdemem::Request::kShutdown:
      break;
    default:
      fail("The request has no command");
    }
    addRecords(response, result["records"].toArray());
    response.set_added_id(result["added_id"].toString().toULongLong());
    response.set_removed(result["removed"].toBool());
    response.set_ok(true);
  } catch (const std::exception &e) {
    response.set_error(e.what());
  }
  return response;
}

QByteArray frame(const gxdemem::Response &response) {
  const std::string serialized = response.SerializeAsString();
  quint32 size = serialized.size();
  QByteArray output;
  do {
    quint8 byte = size & 0x7f;
    size >>= 7;
    output.append(static_cast<char>(byte | (size ? 0x80 : 0)));
  } while (size);
  output.append(serialized.data(), serialized.size());
  return output;
}
} // namespace

namespace Memory {
int runMcp(Database &db, const QString &workspace) {
  QTextStream input(stdin), output(stdout);
  while (!input.atEnd()) {
    const auto line = input.readLine();
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(line.toUtf8(), &error);
    QJsonObject response;
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
      response = rpcError(QJsonValue::Null, -32700, "Invalid JSON-RPC request");
    } else {
      const auto request = document.object();
      if (!request.contains("id"))
        continue;
      const auto id = request["id"];
      const auto method = request["method"].toString();
      QJsonObject result;
      if (method == "initialize") {
        result = {{"protocolVersion", "2024-11-05"},
                  {"capabilities", QJsonObject{{"tools", QJsonObject{}}}},
                  {"serverInfo",
                   QJsonObject{{"name", "gxde-memory"}, {"version", "1.0.0"}}}};
      } else if (method == "ping") {
        // Empty successful result.
      } else if (method == "tools/list") {
        result.insert("tools", QJsonArray{tool(workspace)});
      } else if (method == "tools/call") {
        QString text;
        try {
          const auto params = request["params"].toObject();
          if (params["name"].toString() != "memory")
            fail("Unknown tool");
          if (!params["arguments"].isObject())
            fail("Expected memory arguments");
          text = QString::fromUtf8(
              QJsonDocument(
                  modelCall(db, workspace, params["arguments"].toObject()))
                  .toJson(QJsonDocument::Compact));
        } catch (const std::exception &e) {
          result.insert("isError", true);
          text = QString::fromUtf8(e.what());
        }
        result.insert("content", QJsonArray{QJsonObject{{"type", "text"},
                                                        {"text", text}}});
      } else
        response = rpcError(id, -32601, "Unknown method");
      if (response.isEmpty())
        response = {{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    }
    output << QJsonDocument(response).toJson(QJsonDocument::Compact)
           << Qt::endl;
  }
  return 0;
}

int runTcp(Database &db) {
  QTcpServer server;
  if (!server.listen(QHostAddress::LocalHost, 0))
    fail(server.errorString());
  QTextStream(stdout) << server.serverPort() << Qt::endl;
  QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
    while (server.hasPendingConnections()) {
      auto *socket = server.nextPendingConnection();
      auto buffer = QSharedPointer<QByteArray>::create();
      QObject::connect(socket, &QTcpSocket::disconnected, socket,
                       &QObject::deleteLater);
      QObject::connect(
          socket, &QTcpSocket::readyRead, socket, [&, socket, buffer]() {
            buffer->append(socket->readAll());
            while (!buffer->isEmpty()) {
              quint32 length = 0;
              int prefix = 0;
              bool complete = false;
              for (; prefix < buffer->size() && prefix < 5; ++prefix) {
                const auto byte = static_cast<quint8>(buffer->at(prefix));
                length |= quint32(byte & 0x7f) << (prefix * 7);
                if (!(byte & 0x80)) {
                  ++prefix;
                  complete = true;
                  break;
                }
              }
              // Bound untrusted frames before allocation or protobuf parsing.
              if ((!complete && prefix == 5) || length > 16 * 1024 * 1024) {
                socket->abort();
                return;
              }
              if (!complete || buffer->size() - prefix < length)
                return;
              gxdemem::Request request;
              const bool parsed =
                  request.ParseFromArray(buffer->constData() + prefix, length);
              buffer->remove(0, prefix + length);
              if (!parsed) {
                socket->abort();
                return;
              }
              const auto response = dispatchProto(db, request);
              socket->write(frame(response));
              if (request.command_case() == gxdemem::Request::kShutdown) {
                server.close();
                QObject::connect(socket, &QTcpSocket::bytesWritten, socket,
                                 [socket]() {
                                   if (!socket->bytesToWrite())
                                     QCoreApplication::quit();
                                 });
                return;
              }
            }
          });
    }
  });
  return QCoreApplication::exec();
}

int runCli(Database &db) {
  QTextStream input(stdin), output(stdout), errors(stderr);
  output << "GXDE AI Memory Management\nEnter help for help.\n";
  while (!input.atEnd()) {
    output << "$ " << Qt::flush;
    const auto line = input.readLine();
    auto args = QProcess::splitCommand(line);
    if (args.isEmpty())
      continue;
    const auto action = args.takeFirst().toLower();
    if (action == "exit")
      return 0;
    if (action == "help") {
      output << "add|remove|search|dump global <value>\n"
                "add|remove|search|dump project <UUID|DIR> <value>\n"
                "dump global|project [workspace] [-f FILE]\nlist "
                "namespace\nexit\n";
      continue;
    }
    try {
      if (action == "list") {
        QJsonObject spaces{{"global", "global"}};
        const auto mapping = db.workspaces();
        for (auto it = mapping.cbegin(); it != mapping.cend(); ++it)
          spaces.insert(it.key(), it.value());
        output << QJsonDocument(spaces).toJson(QJsonDocument::Indented);
        continue;
      }
      if (args.isEmpty() || (args[0] != "global" && args[0] != "project"))
        fail("Expected namespace global or project");
      const bool project = args.takeFirst() == "project";
      if (project && args.isEmpty())
        fail("Expected workspace directory or UUID");
      const QString workspace = project ? args.takeFirst() : QString();
      QString file;
      if (action == "dump" && args.size() == 2 && args[0] == "-f") {
        args.takeFirst();
        file = args.takeFirst();
      }
      if (action != "dump" && args.isEmpty())
        fail("Expected memory content, keyword or id");
      const auto result = db.execute(action, project, workspace, args.join(' '),
                                     qEnvironmentVariable("USER", "unknown"));
      const QByteArray json =
          action == "dump" || action == "search"
              ? QJsonDocument(result["records"].toArray())
                    .toJson(QJsonDocument::Indented)
              : QJsonDocument(result).toJson(QJsonDocument::Compact) + '\n';
      if (file.isEmpty())
        output << json;
      else {
        QFile target(file);
        if (!target.open(QIODevice::WriteOnly) ||
            target.write(json) != json.size())
          fail("Cannot save dump");
      }
    } catch (const std::exception &e) {
      errors << e.what() << Qt::endl;
    }
  }
  return 0;
}
} // namespace Memory
