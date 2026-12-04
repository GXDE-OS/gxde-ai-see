// SPDX-FileCopyrightText: 2026 CharOfString <root@charofstring.cc>
// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>

namespace Memory {
/** Matches Java FileChannel's process lock, including across implementations.
 */
class ProcessLock {
public:
  explicit ProcessLock(const QString &directory);
  ~ProcessLock();
  ProcessLock(const ProcessLock &) = delete;
  ProcessLock &operator=(const ProcessLock &) = delete;

private:
  int m_fd = -1;
};

/** Uses the Java backend's SQLite schema, FTS index and workspace properties.
 */
class Database {
public:
  Database();
  QJsonObject execute(const QString &action, bool project,
                      const QString &workspace = {}, const QString &value = {},
                      const QString &creator = QStringLiteral("assistant"));
  QJsonObject snapshot(const QString &workspace);
  QMap<QString, QString> workspaces();
  QString directory() const { return m_directory; }

private:
  QJsonObject perform(const QString &action, bool project,
                      const QString &workspace, const QString &value,
                      const QString &creator);
  QMap<QString, QString> readMapping() const;
  QString workspaceId(const QString &workspace);
  QString m_directory;
};
} // namespace Memory
