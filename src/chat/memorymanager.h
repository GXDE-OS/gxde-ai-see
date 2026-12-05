// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QJsonObject>

class MemoryManager : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void request(int id, const QString &workspace, const QJsonObject &arguments);
signals:
    void replied(int id, const QJsonObject &result, const QString &error);
};
