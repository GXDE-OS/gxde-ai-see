// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>
#include <functional>

class QObject;
class QProcess;

/** Optional native memory backend; never falls back to a JVM or script. */
namespace MemoryContext {
quint64 revision();
void markChanged();
QString program();
QJsonObject server(const QString &binary, const QString &workspace);
/** An empty result disables memory for this turn. The process belongs to owner. */
QProcess *prepare(QObject *owner, const QString &binary, const QString &workspace,
                  bool snapshot, const std::function<void(const QString &)> &done);
}
