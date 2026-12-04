// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#include "protocol.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QTextStream>
#include <stdexcept>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("gxde-ai-mem-mgr"));
  auto args = app.arguments();
  args.removeFirst();
  try {
    if (args == QStringList{"--help"} || args == QStringList{"-h"}) {
      QTextStream(stdout)
          << "gxde-ai-mem-mgr [--context|--mcp [--workspace DIR]|--external]\n";
      return 0;
    }
    Memory::Database db;
    if (args.isEmpty())
      return Memory::runCli(db);
    const auto mode = args.takeFirst();
    if (mode == "--external" || mode == "-e") {
      if (!args.isEmpty())
        throw std::runtime_error("Unexpected external-mode arguments");
      return Memory::runTcp(db);
    }
    QString workspace;
    if (args.size() == 2 && args[0] == "--workspace" && !args[1].isEmpty())
      workspace = args[1];
    else if (!args.isEmpty())
      throw std::runtime_error("Expected [--workspace DIR]");
    if (mode == "--context") {
      QTextStream(stdout) << QJsonDocument(db.snapshot(workspace))
                                 .toJson(QJsonDocument::Compact)
                          << Qt::endl;
      return 0;
    }
    if (mode == "--mcp")
      return Memory::runMcp(db, workspace);
    throw std::runtime_error("Unknown memory mode");
  } catch (const std::exception &e) {
    QTextStream(stderr) << "Memory backend failed: " << e.what() << Qt::endl;
    return 1;
  }
}
