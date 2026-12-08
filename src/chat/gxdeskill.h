// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>

namespace GxdeSkill {
QString installPath();
QString coreExtensionPath();
bool installForCurrentUser(QString *error = nullptr);
}
