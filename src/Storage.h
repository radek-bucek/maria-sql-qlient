// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QSqlDatabase>
#include <QString>

#include "ConnectionInfo.h"

class Storage : public QObject
{
    Q_OBJECT
public:
    struct HistoryEntry
    {
        qint64    id;
        QDateTime ts;
        QString   query;
    };

    static Storage& instance();

    bool init();

    QList<ConnectionInfo> connections() const;
    int                   addConnection(const ConnectionInfo& info);
    void                  updateConnection(const ConnectionInfo& info);
    void                  removeConnection(int id);

    void                 addHistory(int connectionId, const QString& query);
    void                 removeHistory(qint64 id);
    void                 removeHistoryByDay(int connectionId, const QString& dateStr);
    QList<HistoryEntry>  history(int connectionId, int limit = 2000) const;

signals:
    void connectionsChanged();
    void historyChanged(int connectionId);

private:
    Storage();
    QSqlDatabase m_db;
};
