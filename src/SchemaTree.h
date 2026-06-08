// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QWidget>

class QSqlDatabase;
class QTreeWidget;
class QTreeWidgetItem;

class SchemaTree : public QWidget
{
    Q_OBJECT
public:
    explicit SchemaTree(QSqlDatabase* db, QWidget* parent = nullptr);

signals:
    void sqlFragmentActivated(const QString& sql);
    void defaultDatabaseChanged(const QString& dbName);
    void openSqlInNewTab(const QString& sql);

public slots:
    void refresh();

private slots:
    void onItemExpanded(QTreeWidgetItem* item);
    void onItemActivated(QTreeWidgetItem* item, int col);
    void onContextMenu(const QPoint& pos);

private:
    enum NodeKind {
        DatabaseNode = 1,
        TablesFolder,
        ViewsFolder,
        ProceduresFolder,
        FunctionsFolder,
        TableNode,
        ViewNode,
        ProcedureNode,
        FunctionNode,
        ColumnNode,
    };

    void loadDatabaseChildren(QTreeWidgetItem* dbItem);
    void loadTablesFolder(QTreeWidgetItem* folder);
    void loadViewsFolder(QTreeWidgetItem* folder);
    void loadRoutines(QTreeWidgetItem* folder, const QString& type);
    void loadColumns(QTreeWidgetItem* tableItem);

    static QTreeWidgetItem* makeItem(QTreeWidgetItem* parent, const QString& text, int kind, const QString& payload = {});

    void applyDefaultBold();

    // Re-loads only the children of `item`, preserving the expansion state of
    // the rest of the tree. Works for any node whose kind onItemExpanded()
    // can handle (folders, databases, tables/views with columns).
    void reloadFolder(QTreeWidgetItem* item);

    // Returns the body of "SHOW CREATE <kind> `db`.`name`" (i.e. the CREATE
    // TABLE / VIEW / PROCEDURE / FUNCTION statement), or empty on error.
    QString fetchCreateSql(const QString& kind, const QString& db, const QString& name);

    // DROP TABLE / VIEW / PROCEDURE / FUNCTION. Shows a warning on error.
    bool dropObject(const QString& kind, const QString& db, const QString& name);

    QSqlDatabase* m_db   = nullptr;
    QTreeWidget*  m_tree = nullptr;
    QString       m_defaultDb;
};
