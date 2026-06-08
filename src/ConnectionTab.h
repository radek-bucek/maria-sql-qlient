// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QSqlDatabase>
#include <QWidget>

#include "ConnectionInfo.h"

class QSplitter;
class QTabWidget;
class SchemaTree;
class HistoryWidget;
class QueryWidget;

class ConnectionTab : public QWidget
{
    Q_OBJECT
public:
    explicit ConnectionTab(const ConnectionInfo& info, QWidget* parent = nullptr);
    ~ConnectionTab() override;

    bool isConnected() const { return m_db.isOpen(); }

    int connectionId() const { return m_info.id; }
    QSqlDatabase& database() { return m_db; }
    quint64 processId() const { return m_processId; }

    // Sends "KILL QUERY <processId>" over a separate connection.
    // Safe to call from any thread that can dispatch a QSqlQuery on m_killDb
    // (currently only the main thread).
    void killCurrentQuery();

public slots:
    void useHistoryQuery(const QString& q);

private slots:
    void addQueryTab();
    void closeQueryTab(int index);
    void onSchemaItemActivated(const QString& sqlFragment);

private:
    QueryWidget* currentQuery() const;

    ConnectionInfo m_info;
    QSqlDatabase   m_db;
    QSqlDatabase   m_killDb;
    quint64        m_processId = 0;

    QSplitter*     m_split   = nullptr;
    SchemaTree*    m_tree    = nullptr;
    QTabWidget*    m_queries = nullptr;
    HistoryWidget* m_history = nullptr;
};
