// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "Storage.h"

#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>

Storage& Storage::instance()
{
    static Storage s;
    return s;
}

Storage::Storage() = default;

bool Storage::init()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);

    m_db = QSqlDatabase::addDatabase("QSQLITE", "storage");
    m_db.setDatabaseName(dir + "/storage.sqlite");
    if (!m_db.open())
        return false;

    QSqlQuery q(m_db);
    q.exec(R"(
        CREATE TABLE IF NOT EXISTS connections (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL,
            host TEXT NOT NULL,
            port INTEGER NOT NULL,
            user TEXT NOT NULL,
            password TEXT,
            save_password INTEGER NOT NULL DEFAULT 0,
            default_database TEXT
        )
    )");
    q.exec(R"(
        CREATE TABLE IF NOT EXISTS history (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            connection_id INTEGER NOT NULL,
            ts TEXT NOT NULL,
            query TEXT NOT NULL
        )
    )");
    q.exec("CREATE INDEX IF NOT EXISTS idx_history_conn_ts ON history(connection_id, ts DESC)");
    return true;
}

QList<ConnectionInfo> Storage::connections() const
{
    QList<ConnectionInfo> out;
    QSqlQuery q(m_db);
    q.exec("SELECT id, name, host, port, user, password, save_password, default_database "
           "FROM connections ORDER BY name");
    while (q.next()) {
        ConnectionInfo c;
        c.id              = q.value(0).toInt();
        c.name            = q.value(1).toString();
        c.host            = q.value(2).toString();
        c.port            = q.value(3).toInt();
        c.user            = q.value(4).toString();
        c.password        = q.value(5).toString();
        c.savePassword    = q.value(6).toBool();
        c.defaultDatabase = q.value(7).toString();
        out.push_back(c);
    }
    return out;
}

int Storage::addConnection(const ConnectionInfo& info)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO connections (name, host, port, user, password, save_password, default_database) "
              "VALUES (?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(info.name);
    q.addBindValue(info.host);
    q.addBindValue(info.port);
    q.addBindValue(info.user);
    q.addBindValue(info.savePassword ? info.password : QString());
    q.addBindValue(info.savePassword ? 1 : 0);
    q.addBindValue(info.defaultDatabase);
    if (!q.exec())
        return -1;
    int id = q.lastInsertId().toInt();
    emit connectionsChanged();
    return id;
}

void Storage::updateConnection(const ConnectionInfo& info)
{
    QSqlQuery q(m_db);
    q.prepare("UPDATE connections SET name=?, host=?, port=?, user=?, password=?, save_password=?, default_database=? "
              "WHERE id=?");
    q.addBindValue(info.name);
    q.addBindValue(info.host);
    q.addBindValue(info.port);
    q.addBindValue(info.user);
    q.addBindValue(info.savePassword ? info.password : QString());
    q.addBindValue(info.savePassword ? 1 : 0);
    q.addBindValue(info.defaultDatabase);
    q.addBindValue(info.id);
    q.exec();
    emit connectionsChanged();
}

void Storage::removeConnection(int id)
{
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM connections WHERE id=?");
    q.addBindValue(id);
    q.exec();
    QSqlQuery h(m_db);
    h.prepare("DELETE FROM history WHERE connection_id=?");
    h.addBindValue(id);
    h.exec();
    emit connectionsChanged();
}

void Storage::addHistory(int connectionId, const QString& query)
{
    if (connectionId < 0 || query.trimmed().isEmpty())
        return;
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO history (connection_id, ts, query) VALUES (?, ?, ?)");
    q.addBindValue(connectionId);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(query);
    q.exec();
    emit historyChanged(connectionId);
}

void Storage::removeHistory(qint64 id)
{
    QSqlQuery sel(m_db);
    sel.prepare("SELECT connection_id FROM history WHERE id=?");
    sel.addBindValue(id);
    if (!sel.exec() || !sel.next())
        return;
    const int cid = sel.value(0).toInt();

    QSqlQuery del(m_db);
    del.prepare("DELETE FROM history WHERE id=?");
    del.addBindValue(id);
    if (del.exec())
        emit historyChanged(cid);
}

void Storage::removeHistoryByDay(int connectionId, const QString& dateStr)
{
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM history WHERE connection_id=? AND substr(ts, 1, 10)=?");
    q.addBindValue(connectionId);
    q.addBindValue(dateStr);
    if (q.exec())
        emit historyChanged(connectionId);
}

QList<Storage::HistoryEntry> Storage::history(int connectionId, int limit) const
{
    QList<HistoryEntry> out;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, ts, query FROM history WHERE connection_id=? ORDER BY ts DESC LIMIT ?");
    q.addBindValue(connectionId);
    q.addBindValue(limit);
    q.exec();
    while (q.next()) {
        HistoryEntry e;
        e.id    = q.value(0).toLongLong();
        e.ts    = QDateTime::fromString(q.value(1).toString(), Qt::ISODate);
        e.query = q.value(2).toString();
        out.push_back(e);
    }
    return out;
}
