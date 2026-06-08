// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QString>

struct ConnectionInfo
{
    int     id              = -1;
    QString name;
    QString host            = "localhost";
    int     port            = 3306;
    QString user            = "root";
    QString password;
    bool    savePassword    = false;
    QString defaultDatabase;
};
