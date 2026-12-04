// SPDX-FileCopyrightText: 2026 CharOfString <root@charofstring.cc>
// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Port of memory_management's DataBaseHandler and memory database factories.
#include "database.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>
#include <cerrno>
#include <fcntl.h>
#include <sqlite3.h>
#include <stdexcept>
#include <unistd.h>

namespace {
[[noreturn]] void fail(const QString &message) {
  throw std::runtime_error(message.toStdString());
}
QString quoted(QString name) {
  return '"' + name.replace('"', QStringLiteral("\"\"")) + '"';
}

class Sqlite {
public:
  explicit Sqlite(const QString &path) {
    const int result =
        sqlite3_open_v2(QFile::encodeName(path).constData(), &db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (result != SQLITE_OK) {
      const QString error = db ? QString::fromUtf8(sqlite3_errmsg(db))
                               : QStringLiteral("Cannot open SQLite");
      sqlite3_close(db);
      db = nullptr;
      fail(error);
    }
    sqlite3_busy_timeout(db, 5000);
  }
  ~Sqlite() { sqlite3_close(db); }
  void exec(const QString &sql) {
    if (sqlite3_exec(db, sql.toUtf8().constData(), nullptr, nullptr, nullptr) !=
        SQLITE_OK)
      fail(QString::fromUtf8(sqlite3_errmsg(db)));
  }
  sqlite3 *db = nullptr;
};

class Statement {
public:
  Statement(Sqlite &database, const QString &sql) : db(database.db) {
    if (sqlite3_prepare_v2(db, sql.toUtf8().constData(), -1, &statement,
                           nullptr) != SQLITE_OK)
      fail(QString::fromUtf8(sqlite3_errmsg(db)));
  }
  ~Statement() { sqlite3_finalize(statement); }
  void bind(int index, const QString &text) {
    const auto utf8 = text.toUtf8();
    if (sqlite3_bind_text(statement, index, utf8.constData(), utf8.size(),
                          SQLITE_TRANSIENT) != SQLITE_OK)
      fail(QString::fromUtf8(sqlite3_errmsg(db)));
  }
  void bindId(const QString &id) {
    bool ok;
    const qlonglong number = id.toLongLong(&ok);
    if (!ok)
      fail(QStringLiteral("Invalid memory id"));
    sqlite3_bind_int64(statement, 1, number);
  }
  bool next() {
    const int result = sqlite3_step(statement);
    if (result == SQLITE_ROW)
      return true;
    if (result != SQLITE_DONE)
      fail(QString::fromUtf8(sqlite3_errmsg(db)));
    return false;
  }
  QString text(int column) const {
    return QString::fromUtf8(
        reinterpret_cast<const char *>(sqlite3_column_text(statement, column)));
  }
  int integer(int column) const {
    return sqlite3_column_int(statement, column);
  }
  QJsonArray records() {
    QJsonArray records;
    while (next()) {
      records.append(QJsonObject{
          {"id", QString::number(sqlite3_column_int64(statement, 0))},
          {"content", text(1)},
          {"creation_time", text(2)},
          {"created_by", text(3)}});
    }
    return records;
  }

private:
  sqlite3 *db;
  sqlite3_stmt *statement = nullptr;
};

bool exists(Sqlite &db, const QString &name, const QString &type) {
  Statement statement(db,
                      "SELECT 1 FROM sqlite_master WHERE name=? AND type=?");
  statement.bind(1, name);
  statement.bind(2, type);
  return statement.next();
}

void ensureSchema(Sqlite &db, const QString &name) {
  const auto table = quoted(name), index = quoted(name + "_fts");
  db.exec("PRAGMA journal_mode=WAL");
  db.exec("BEGIN IMMEDIATE");
  if (!exists(db, name, "table")) {
    db.exec("CREATE TABLE " + table +
            " (id INTEGER PRIMARY KEY AUTOINCREMENT, content TEXT NOT NULL, "
            "creation_time TEXT NOT NULL DEFAULT (datetime('now')), created_by "
            "TEXT NOT NULL)");
  } else {
    Statement columns(db, "PRAGMA table_info(" + table + ")");
    const QStringList names{"id", "content", "creation_time", "created_by"};
    int count = 0;
    while (columns.next()) {
      if (count >= 4 || columns.text(1) != names[count] ||
          columns.text(2).toUpper() != (count ? "TEXT" : "INTEGER") ||
          columns.integer(3) != (count ? 1 : 0) ||
          columns.integer(5) != (count ? 0 : 1))
        fail("Incompatible memory table: " + name);
      ++count;
    }
    Statement ddl(
        db, "SELECT sql FROM sqlite_master WHERE type='table' AND name=?");
    ddl.bind(1, name);
    if (count != 4 || !ddl.next() ||
        !ddl.text(0).contains("AUTOINCREMENT", Qt::CaseInsensitive))
      fail("Incompatible memory table: " + name);
  }
  const bool indexed = exists(db, name + "_fts", "table") &&
                       exists(db, name + "_ai", "trigger") &&
                       exists(db, name + "_ad", "trigger") &&
                       exists(db, name + "_au", "trigger");
  db.exec("CREATE VIRTUAL TABLE IF NOT EXISTS " + index +
          " USING fts5(content, tokenize='trigram')");
  db.exec("CREATE TRIGGER IF NOT EXISTS " + quoted(name + "_ai") +
          " AFTER INSERT ON " + table + " BEGIN INSERT INTO " + index +
          "(rowid, content) VALUES (new.id, new.content); END");
  db.exec("CREATE TRIGGER IF NOT EXISTS " + quoted(name + "_ad") +
          " AFTER DELETE ON " + table + " BEGIN DELETE FROM " + index +
          " WHERE rowid = old.id; END");
  db.exec("CREATE TRIGGER IF NOT EXISTS " + quoted(name + "_au") +
          " AFTER UPDATE ON " + table + " BEGIN DELETE FROM " + index +
          " WHERE rowid = old.id; INSERT INTO " + index +
          "(rowid, content) VALUES (new.id, new.content); END");
  if (!indexed) {
    db.exec("DELETE FROM " + index);
    db.exec("INSERT INTO " + index +
            "(rowid, content) SELECT id, content FROM " + table);
  }
  db.exec("COMMIT");
}

// java.util.Properties stores Latin-1 with backslash escapes, not UTF-8 or INI.
QString unescapeProperty(const QString &input) {
  QString result;
  for (int i = 0; i < input.size(); ++i) {
    if (input[i] != '\\') {
      result += input[i];
      continue;
    }
    if (++i >= input.size()) {
      result += '\\';
      break;
    }
    const QChar ch = input[i];
    if (ch == 'u') {
      bool ok;
      const auto code = input.mid(i + 1, 4).toUShort(&ok, 16);
      if (!ok || i + 4 >= input.size())
        fail("Invalid Unicode escape in workspace mapping");
      result += QChar(code);
      i += 4;
    } else if (ch == 't')
      result += '\t';
    else if (ch == 'r')
      result += '\r';
    else if (ch == 'n')
      result += '\n';
    else if (ch == 'f')
      result += '\f';
    else
      result += ch;
  }
  return result;
}

QString escapeProperty(const QString &text) {
  QString result;
  for (const auto ch : text) {
    const auto code = ch.unicode();
    if (code < 32 || code > 126)
      result += QStringLiteral("\\u%1").arg(static_cast<uint>(code), 4, 16,
                                            QLatin1Char('0'));
    else {
      if (QStringLiteral("\\ =:#!").contains(ch))
        result += '\\';
      result += ch;
    }
  }
  return result;
}
} // namespace

namespace Memory {
ProcessLock::ProcessLock(const QString &directory) {
  if (!QDir().mkpath(directory))
    fail("Cannot create memory directory: " + directory);
  m_fd = ::open(QFile::encodeName(directory + "/process.lock").constData(),
                O_CREAT | O_RDWR | O_CLOEXEC, 0600);
  if (m_fd < 0)
    fail("Cannot open memory process lock");
  struct flock lock{};
  lock.l_type = F_WRLCK;
  lock.l_whence = SEEK_SET;
  QElapsedTimer timer;
  timer.start();
  while (::fcntl(m_fd, F_SETLK, &lock) != 0) {
    if ((errno != EACCES && errno != EAGAIN && errno != EINTR) ||
        timer.elapsed() >= 5000) {
      ::close(m_fd);
      m_fd = -1;
      fail("Memory database is busy or cannot be locked");
    }
    QThread::msleep(25);
  }
}
ProcessLock::~ProcessLock() {
  if (m_fd >= 0)
    ::close(m_fd);
}

Database::Database() {
  const auto base =
      QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  if (base.isEmpty())
    fail("Cannot resolve memory data directory");
  m_directory = QDir(base).filePath("gxde-ai-mem-mgr");
}

QMap<QString, QString> Database::readMapping() const {
  QFile file(m_directory + "/workspace_map.properties");
  QMap<QString, QString> mapping;
  if (!file.exists())
    return mapping;
  if (!file.open(QIODevice::ReadOnly))
    fail("Cannot read workspace mapping");
  const QString raw = QString::fromLatin1(file.readAll());
  QString logical;
  for (QString line : raw.split('\n')) {
    if (line.endsWith('\r'))
      line.chop(1);
    if (!logical.isEmpty()) {
      while (!line.isEmpty() &&
             (line[0] == ' ' || line[0] == '\t' || line[0] == '\f'))
        line.remove(0, 1);
    }
    logical += line;
    int trailing = 0;
    for (int i = logical.size() - 1; i >= 0 && logical[i] == '\\'; --i)
      ++trailing;
    if (trailing % 2) {
      logical.chop(1);
      continue;
    }
    const QString entry = logical;
    logical.clear();
    int first = 0;
    while (
        first < entry.size() &&
        (entry[first] == ' ' || entry[first] == '\t' || entry[first] == '\f'))
      ++first;
    if (first == entry.size() || entry[first] == '#' || entry[first] == '!')
      continue;
    int split = first;
    bool escaped = false;
    for (; split < entry.size(); ++split) {
      const auto ch = entry[split];
      if (!escaped &&
          (ch == '=' || ch == ':' || ch == ' ' || ch == '\t' || ch == '\f'))
        break;
      if (!escaped && ch == '\\')
        escaped = true;
      else
        escaped = false;
    }
    int value = split;
    while (
        value < entry.size() &&
        (entry[value] == ' ' || entry[value] == '\t' || entry[value] == '\f'))
      ++value;
    if (value < entry.size() && (entry[value] == '=' || entry[value] == ':'))
      ++value;
    while (
        value < entry.size() &&
        (entry[value] == ' ' || entry[value] == '\t' || entry[value] == '\f'))
      ++value;
    mapping.insert(unescapeProperty(entry.mid(first, split - first)),
                   unescapeProperty(entry.mid(value)));
  }
  if (!logical.isEmpty())
    fail("Incomplete workspace mapping entry");
  return mapping;
}

QString Database::workspaceId(const QString &workspace) {
  if (workspace.isEmpty())
    fail("A workspace is required");
  auto mapping = readMapping();
  static const QRegularExpression uuid(
      "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]"
      "{12}$");
  if (uuid.match(workspace).hasMatch()) {
    if (!mapping.values().contains(workspace))
      fail("Unknown workspace UUID");
    return workspace;
  }
  const auto key = QDir::cleanPath(QFileInfo(workspace).absoluteFilePath());
  if (mapping.contains(key)) {
    if (!uuid.match(mapping[key]).hasMatch())
      fail("Invalid workspace UUID in mapping");
    return mapping[key];
  }
  const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  mapping.insert(key, id);
  QSaveFile output(m_directory + "/workspace_map.properties");
  if (!output.open(QIODevice::WriteOnly))
    fail("Cannot write workspace mapping");
  QByteArray contents("# Workspace path to UUID mapping.\n");
  for (auto it = mapping.cbegin(); it != mapping.cend(); ++it)
    contents +=
        (escapeProperty(it.key()) + '=' + escapeProperty(it.value()) + '\n')
            .toLatin1();
  if (output.write(contents) != contents.size() || !output.commit())
    fail("Cannot save workspace mapping");
  return id;
}

QMap<QString, QString> Database::workspaces() {
  ProcessLock lock(m_directory);
  return readMapping();
}

QJsonObject Database::snapshot(const QString &workspace) {
  ProcessLock lock(m_directory);
  QJsonObject result{{"global", perform("dump", false, {}, {}, {})["records"]}};
  if (!workspace.isEmpty()) {
    result.insert("workspace", workspace);
    result.insert("project",
                  perform("dump", true, workspace, {}, {})["records"]);
  }
  return result;
}

QJsonObject Database::execute(const QString &action, bool project,
                              const QString &workspace, const QString &value,
                              const QString &creator) {
  ProcessLock lock(m_directory);
  return perform(action, project, workspace, value, creator);
}

QJsonObject Database::perform(const QString &action, bool project,
                              const QString &workspace, const QString &value,
                              const QString &creator) {
  const QString name =
      project ? workspaceId(workspace) : QStringLiteral("memory");
  Sqlite db(m_directory +
            (project ? "/project_memory.db" : "/global_memory.db"));
  ensureSchema(db, name);
  const auto table = quoted(name);
  QJsonObject result{
      {"records", QJsonArray{}}, {"added_id", "0"}, {"removed", false}};
  if (action == "add") {
    Statement insert(db, "INSERT INTO " + table +
                             " (content, created_by) VALUES (?, ?)");
    insert.bind(1, value);
    insert.bind(2, creator);
    insert.next();
    result.insert("added_id",
                  QString::number(sqlite3_last_insert_rowid(db.db)));
  } else if (action == "remove") {
    Statement remove(db, "DELETE FROM " + table + " WHERE id=?");
    remove.bindId(value);
    remove.next();
    result.insert("removed", sqlite3_changes(db.db) > 0);
  } else if (action == "dump" || action == "search") {
    QString sql = "SELECT id, content, creation_time, created_by FROM " + table;
    QString parameter;
    if (action == "search" && !value.trimmed().isEmpty()) {
      const auto tokens =
          value.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
      bool like = false;
      for (const auto &token : tokens)
        if (token.size() < 3)
          like = true;
      if (like) {
        sql += " WHERE content LIKE ? ESCAPE '\\'";
        parameter = value;
        parameter.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
        parameter = '%' + parameter + '%';
      } else {
        const auto index = quoted(name + "_fts");
        sql += " WHERE id IN (SELECT rowid FROM " + index + " WHERE " + index +
               " MATCH ?)";
        QStringList phrases;
        for (QString token : tokens)
          phrases.append('"' + token.replace('"', QStringLiteral("\"\"")) +
                         '"');
        parameter = phrases.join(' ');
      }
    }
    Statement select(db, sql + " ORDER BY id");
    if (!parameter.isNull())
      select.bind(1, parameter);
    result.insert("records", select.records());
  } else
    fail("Unknown memory action");
  return result;
}
} // namespace Memory
