// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "database.h"
namespace Memory {
int runMcp(Database &db, const QString &workspace);
int runTcp(Database &db);
int runCli(Database &db);
} // namespace Memory
