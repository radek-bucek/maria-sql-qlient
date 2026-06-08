// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "ConnectionTab.h"

#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QSqlError>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

#include "HistoryWidget.h"
#include "QueryWidget.h"
#include "SchemaTree.h"
#include "Storage.h"

ConnectionTab::ConnectionTab(const ConnectionInfo& info, QWidget* parent)
    : QWidget(parent), m_info(info)
{
    const QString connName =
        QStringLiteral("conn-%1-%2").arg(info.id).arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    m_db = QSqlDatabase::addDatabase("QMYSQL", connName);
    m_db.setHostName(info.host);
    m_db.setPort(info.port);
    m_db.setUserName(info.user);
    m_db.setPassword(info.password);
    if (!info.defaultDatabase.isEmpty())
        m_db.setDatabaseName(info.defaultDatabase);

    m_split   = new QSplitter(Qt::Horizontal, this);
    m_tree    = new SchemaTree(&m_db, this);
    m_queries = new QTabWidget(this);
    m_history = new HistoryWidget(info.id, this);

    m_queries->setTabsClosable(true);
    m_queries->setDocumentMode(true);
    m_queries->setMovable(true);

    auto* corner = new QToolButton(m_queries);
    corner->setText("+");
    corner->setToolTip(tr("New query"));
    corner->setAutoRaise(true);
    m_queries->setCornerWidget(corner, Qt::TopLeftCorner);

    m_split->addWidget(m_tree);
    m_split->addWidget(m_queries);
    m_split->addWidget(m_history);
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 4);
    m_split->setStretchFactor(2, 1);
    m_split->setSizes({240, 900, 260});
    m_split->setHandleWidth(3);
    m_split->setChildrenCollapsible(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(3, 0, 3, 3);
    root->addWidget(m_split);

    connect(corner, &QToolButton::clicked, this, &ConnectionTab::addQueryTab);
    connect(m_queries, &QTabWidget::tabCloseRequested, this, &ConnectionTab::closeQueryTab);
    connect(m_tree, &SchemaTree::sqlFragmentActivated, this, &ConnectionTab::onSchemaItemActivated);
    connect(m_tree, &SchemaTree::openSqlInNewTab, this, [this](const QString& sql) {
        addQueryTab();
        if (auto* q = currentQuery())
            q->setText(sql);
    });
    connect(m_tree, &SchemaTree::defaultDatabaseChanged, this, [this] {
        // Refresh validation of every open query tab — a query that failed with
        // "no database selected" should clear once the user picks a default DB.
        for (int i = 0; i < m_queries->count(); ++i)
            if (auto* q = qobject_cast<QueryWidget*>(m_queries->widget(i)))
                q->validate();
    });
    connect(m_history, &HistoryWidget::useQuery, this, &ConnectionTab::useHistoryQuery);

    if (!m_db.open()) {
        QMessageBox::warning(this, tr("MySQL"),
                             tr("Failed to connect:\n%1").arg(m_db.lastError().text()));
    } else {
        // Remember the MySQL thread id of the main connection so we can later
        // KILL QUERY <id> from a separate connection.
        QSqlQuery q(m_db);
        if (q.exec(QStringLiteral("SELECT CONNECTION_ID()")) && q.next())
            m_processId = q.value(0).toULongLong();

        // Auxiliary connection used only to issue KILL QUERY against the main
        // one. A second physical TCP/Unix connection to MySQL is required
        // because the main one is blocked while a long query runs.
        const QString killName =
            QStringLiteral("kill-%1-%2").arg(info.id).arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        m_killDb = QSqlDatabase::addDatabase("QMYSQL", killName);
        m_killDb.setHostName(info.host);
        m_killDb.setPort(info.port);
        m_killDb.setUserName(info.user);
        m_killDb.setPassword(info.password);
        if (!info.defaultDatabase.isEmpty())
            m_killDb.setDatabaseName(info.defaultDatabase);
        m_killDb.open();

        m_tree->refresh();
    }

    addQueryTab();
}

void ConnectionTab::killCurrentQuery()
{
    if (m_processId == 0 || !m_killDb.isOpen())
        return;
    QSqlQuery q(m_killDb);
    q.exec(QStringLiteral("KILL QUERY %1").arg(m_processId));
}

ConnectionTab::~ConnectionTab()
{
    // Destroy the QTabWidget (and through it, all QueryWidgets) BEFORE we close
    // the database connections. Each QueryWidget's destructor calls
    // killCurrentQuery() via this ConnectionTab and then blocks until its
    // worker thread returns, so the kill connection must still be open at
    // that moment.
    if (m_queries) {
        delete m_queries;
        m_queries = nullptr;
    }

    const QString name = m_db.connectionName();
    if (m_db.isOpen())
        m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(name);

    if (m_killDb.isValid()) {
        const QString killName = m_killDb.connectionName();
        if (m_killDb.isOpen())
            m_killDb.close();
        m_killDb = QSqlDatabase();
        QSqlDatabase::removeDatabase(killName);
    }
}

void ConnectionTab::addQueryTab()
{
    auto* q = new QueryWidget(&m_db, m_info.id, this, this);
    int idx = m_queries->addTab(q, tr("Query %1").arg(m_queries->count() + 1));
    m_queries->setCurrentIndex(idx);
}

void ConnectionTab::closeQueryTab(int index)
{
    QWidget* w = m_queries->widget(index);
    if (!w)
        return;
    m_queries->removeTab(index);
    w->deleteLater();
    if (m_queries->count() == 0)
        addQueryTab();
}

QueryWidget* ConnectionTab::currentQuery() const
{
    return qobject_cast<QueryWidget*>(m_queries->currentWidget());
}

void ConnectionTab::onSchemaItemActivated(const QString& sqlFragment)
{
    QueryWidget* q = currentQuery();
    if (!q)
        return;
    q->insertText(sqlFragment);
}

void ConnectionTab::useHistoryQuery(const QString& sql)
{
    QueryWidget* q = currentQuery();
    if (!q) {
        addQueryTab();
        q = currentQuery();
    }
    if (q)
        q->setText(sql);
}
