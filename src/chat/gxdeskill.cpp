// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#include "gxdeskill.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {
QString sourceSkillPath()
{
    const QString installed = QStringLiteral("/usr/share/gxde-ai-see/skills/gxde-os/SKILL.md");
    if (QFileInfo::exists(installed)) return installed;
    const QString fromPrefix = QDir(QCoreApplication::applicationDirPath()).filePath(
        QStringLiteral("../share/gxde-ai-see/skills/gxde-os/SKILL.md"));
    if (QFileInfo::exists(fromPrefix)) return fromPrefix;
    return QDir(QCoreApplication::applicationDirPath()).filePath(
        QStringLiteral("../../data/skills/gxde-os/SKILL.md"));
}
}

QString GxdeSkill::installPath() { return sourceSkillPath(); }

QString GxdeSkill::coreExtensionPath()
{
    return QDir::home().filePath(QStringLiteral(".gemini/skills/gxde-os"));
}

bool GxdeSkill::installForCurrentUser(QString *error)
{
    const QString source = sourceSkillPath();
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("GXDE OS skill resource is unavailable");
        return false;
    }
    const QString dir = coreExtensionPath();
    if (!QDir().mkpath(dir)) {
        if (error) *error = QStringLiteral("Cannot create AI Core extension directory");
        return false;
    }
    const QString destination = QDir(dir).filePath(QStringLiteral("SKILL.md"));
    if (QFileInfo(destination).exists()) {
        QFile::remove(destination);
    }
    QFile output(destination);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("Cannot install GXDE OS skill for this user");
        return false;
    }
    if (output.write(input.readAll()) < 0) {
        if (error) *error = QStringLiteral("Cannot write GXDE OS skill");
        return false;
    }
    return true;
}
