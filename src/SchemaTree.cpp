// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "SchemaTree.h"

#include <QHBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

namespace {
constexpr int RolePayload = Qt::UserRole + 1;
constexpr int RoleKind    = Qt::UserRole + 2;
constexpr int RoleLoaded  = Qt::UserRole + 3;
constexpr int RoleDbName  = Qt::UserRole + 4;
}

SchemaTree::SchemaTree(QSqlDatabase* db, QWidget* parent)
    : QWidget(parent), m_db(db)
{
    auto* refreshBtn = new QPushButton(tr("Refresh"), this);

    auto* head = new QHBoxLayout;
    head->setContentsMargins(0, 0, 0, 0);
    head->addStretch(1);
    head->addWidget(refreshBtn);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(1);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 4, 0, 0);
    root->setSpacing(4);
    root->addLayout(head);
    root->addWidget(m_tree, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &SchemaTree::refresh);
    connect(m_tree, &QTreeWidget::itemExpanded,  this, &SchemaTree::onItemExpanded);
    connect(m_tree, &QTreeWidget::itemActivated, this, &SchemaTree::onItemActivated);
    connect(m_tree, &QWidget::customContextMenuRequested,
            this, &SchemaTree::onContextMenu);
}

QTreeWidgetItem* SchemaTree::makeItem(QTreeWidgetItem* parent, const QString& text, int kind, const QString& payload)
{
    auto* it = new QTreeWidgetItem(parent, {text});
    it->setData(0, RoleKind, kind);
    it->setData(0, RolePayload, payload);
    return it;
}

void SchemaTree::refresh()
{
    m_tree->clear();
    if (!m_db || !m_db->isOpen())
        return;

    {
        QSqlQuery cur(*m_db);
        if (cur.exec(QStringLiteral("SELECT DATABASE()")) && cur.next())
            m_defaultDb = cur.value(0).toString();
    }

    QSqlQuery q(*m_db);
    if (!q.exec("SHOW DATABASES"))
        return;

    while (q.next()) {
        const QString db = q.value(0).toString();
        auto* it         = new QTreeWidgetItem(m_tree, {db});
        it->setData(0, RoleKind, DatabaseNode);
        it->setData(0, RoleDbName, db);
        new QTreeWidgetItem(it, {QStringLiteral("…")});
    }
    applyDefaultBold();
}

void SchemaTree::applyDefaultBold()
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* it = m_tree->topLevelItem(i);
        if (it->data(0, RoleKind).toInt() != DatabaseNode)
            continue;
        const bool bold = it->data(0, RoleDbName).toString()
                              .compare(m_defaultDb, Qt::CaseInsensitive) == 0;
        QFont f = it->font(0);
        f.setBold(bold);
        it->setFont(0, f);
    }
}

void SchemaTree::onContextMenu(const QPoint& pos)
{
    QTreeWidgetItem* item = m_tree->itemAt(pos);
    if (!item)
        return;

    const int     kind    = item->data(0, RoleKind).toInt();
    const QString payload = item->data(0, RolePayload).toString();
    const int     dot     = payload.indexOf(QLatin1Char('.'));
    const QString objDb   = (dot >= 0) ? payload.left(dot)     : QString();
    const QString objName = (dot >= 0) ? payload.mid(dot + 1)  : payload;

    if (kind == DatabaseNode) {
        const QString db = item->data(0, RoleDbName).toString();

        QMenu menu(this);
        QAction* actSet = menu.addAction(tr("Set as default DB"));
        QAction* actDel = menu.addAction(tr("Delete DB..."));
        actSet->setEnabled(db.compare(m_defaultDb, Qt::CaseInsensitive) != 0);

        QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
        if (!chosen)
            return;

        if (chosen == actSet) {
            QSqlQuery q(*m_db);
            if (q.exec(QStringLiteral("USE `%1`").arg(db))) {
                m_defaultDb = db;
                applyDefaultBold();
                emit defaultDatabaseChanged(m_defaultDb);
            } else {
                QMessageBox::warning(this, tr("MySQL"), q.lastError().text());
            }
        } else if (chosen == actDel) {
            const auto r = QMessageBox::question(
                this, tr("Delete database"),
                tr("Really delete database '%1'?\nThis cannot be undone.").arg(db),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (r != QMessageBox::Yes)
                return;
            QSqlQuery q(*m_db);
            if (!q.exec(QStringLiteral("DROP DATABASE `%1`").arg(db))) {
                QMessageBox::warning(this, tr("MySQL"), q.lastError().text());
                return;
            }
            if (db.compare(m_defaultDb, Qt::CaseInsensitive) == 0)
                m_defaultDb.clear();
            // Remove just this DB's top-level item — keep other databases'
            // expansion state intact. (A full refresh would collapse them.)
            const int idx = m_tree->indexOfTopLevelItem(item);
            if (idx >= 0)
                delete m_tree->takeTopLevelItem(idx);
        }
        return;
    }

    // Table / View / Procedure / Function: same two-action menu.
    if (kind == TableNode || kind == ViewNode || kind == ProcedureNode || kind == FunctionNode) {
        QString kindWord;   // SQL keyword
        QString kindLabel;  // user-facing word
        switch (kind) {
        case TableNode:     kindWord = QStringLiteral("TABLE");     kindLabel = tr("table");     break;
        case ViewNode:      kindWord = QStringLiteral("VIEW");      kindLabel = tr("view");      break;
        case ProcedureNode: kindWord = QStringLiteral("PROCEDURE"); kindLabel = tr("procedure"); break;
        case FunctionNode:  kindWord = QStringLiteral("FUNCTION");  kindLabel = tr("function");  break;
        }

        QMenu menu(this);
        QAction* actShow = menu.addAction(tr("Show CREATE statement"));
        QAction* actDrop = menu.addAction(tr("Drop %1...").arg(kindLabel));

        QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
        if (!chosen)
            return;

        if (chosen == actShow) {
            const QString sql = fetchCreateSql(kindWord, objDb, objName);
            if (!sql.isEmpty())
                emit openSqlInNewTab(sql);
        } else if (chosen == actDrop) {
            const auto r = QMessageBox::question(
                this, tr("Drop %1").arg(kindLabel),
                tr("Really drop %1 '%2.%3'?\nThis cannot be undone.")
                    .arg(kindLabel, objDb, objName),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (r != QMessageBox::Yes)
                return;
            // Capture parent BEFORE the drop — reloadFolder() destroys `item`.
            QTreeWidgetItem* parent = item->parent();
            if (dropObject(kindWord, objDb, objName))
                reloadFolder(parent);
        }
        return;
    }

    // Column: just drop.
    if (kind == ColumnNode) {
        QTreeWidgetItem* parent = item->parent();
        if (!parent || parent->data(0, RoleKind).toInt() != TableNode)
            return;
        const QString tablePayload = parent->data(0, RolePayload).toString();
        const int     d            = tablePayload.indexOf(QLatin1Char('.'));
        if (d < 0)
            return;
        const QString tblDb   = tablePayload.left(d);
        const QString tblName = tablePayload.mid(d + 1);
        const QString colName = payload; // ColumnNode payload is the bare column name

        QMenu menu(this);
        QAction* actDrop = menu.addAction(tr("Drop column..."));
        QAction* chosen  = menu.exec(m_tree->viewport()->mapToGlobal(pos));
        if (chosen != actDrop)
            return;

        const auto r = QMessageBox::question(
            this, tr("Drop column"),
            tr("Really drop column '%1' from '%2.%3'?\nThis cannot be undone.")
                .arg(colName, tblDb, tblName),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (r != QMessageBox::Yes)
            return;

        QSqlQuery q(*m_db);
        if (!q.exec(QStringLiteral("ALTER TABLE `%1`.`%2` DROP COLUMN `%3`")
                        .arg(tblDb, tblName, colName))) {
            QMessageBox::warning(this, tr("MySQL"), q.lastError().text());
            return;
        }
        // Reload just this table's columns — leave other databases/tables alone.
        reloadFolder(parent);
        return;
    }
}

void SchemaTree::reloadFolder(QTreeWidgetItem* item)
{
    if (!item)
        return;
    qDeleteAll(item->takeChildren());
    item->setData(0, RoleLoaded, false);
    onItemExpanded(item); // re-loads + flips RoleLoaded back to true
}

QString SchemaTree::fetchCreateSql(const QString& kind, const QString& db, const QString& name)
{
    if (!m_db || !m_db->isOpen())
        return {};
    QSqlQuery q(*m_db);
    if (!q.exec(QStringLiteral("SHOW CREATE %1 `%2`.`%3`").arg(kind, db, name))) {
        QMessageBox::warning(this, tr("MySQL"), q.lastError().text());
        return {};
    }
    if (!q.next())
        return {};
    // The column name starts with "Create" for all four SHOW CREATE flavours
    // ("Create Table", "Create View", "Create Procedure", "Create Function").
    // Fall back to the second column if none matched (documented layout).
    const QSqlRecord rec = q.record();
    QString createSql;
    for (int i = 0; i < rec.count(); ++i) {
        if (rec.fieldName(i).startsWith(QLatin1String("Create"), Qt::CaseInsensitive)) {
            createSql = q.value(i).toString();
            break;
        }
    }
    if (createSql.isEmpty() && rec.count() > 1)
        createSql = q.value(1).toString();
    if (createSql.isEmpty())
        return {};

    // Stored routines need DELIMITER wrapping because their body contains `;`
    // between statements inside BEGIN..END. Without changing the delimiter the
    // mysql-cli — and our own splitter — would chop the body apart.
    if (kind == QLatin1String("PROCEDURE") || kind == QLatin1String("FUNCTION"))
        return QStringLiteral("DELIMITER //\n\n%1 //\n\nDELIMITER ;\n").arg(createSql);

    return createSql;
}

bool SchemaTree::dropObject(const QString& kind, const QString& db, const QString& name)
{
    if (!m_db || !m_db->isOpen())
        return false;
    QSqlQuery q(*m_db);
    if (!q.exec(QStringLiteral("DROP %1 `%2`.`%3`").arg(kind, db, name))) {
        QMessageBox::warning(this, tr("MySQL"), q.lastError().text());
        return false;
    }
    return true;
}

void SchemaTree::onItemExpanded(QTreeWidgetItem* item)
{
    if (!item)
        return;
    if (item->data(0, RoleLoaded).toBool())
        return;

    const int kind = item->data(0, RoleKind).toInt();
    switch (kind) {
    case DatabaseNode:     loadDatabaseChildren(item); break;
    case TablesFolder:     loadTablesFolder(item); break;
    case ViewsFolder:      loadViewsFolder(item); break;
    case ProceduresFolder: loadRoutines(item, "PROCEDURE"); break;
    case FunctionsFolder:  loadRoutines(item, "FUNCTION"); break;
    case TableNode:
    case ViewNode:         loadColumns(item); break;
    default: break;
    }
    item->setData(0, RoleLoaded, true);
}

void SchemaTree::loadDatabaseChildren(QTreeWidgetItem* dbItem)
{
    qDeleteAll(dbItem->takeChildren());

    const QString db = dbItem->data(0, RoleDbName).toString();

    auto* tables = makeItem(dbItem, tr("Tables"), TablesFolder, db);
    new QTreeWidgetItem(tables, {QStringLiteral("…")});

    auto* views = makeItem(dbItem, tr("Views"), ViewsFolder, db);
    new QTreeWidgetItem(views, {QStringLiteral("…")});

    auto* procs = makeItem(dbItem, tr("Procedures"), ProceduresFolder, db);
    new QTreeWidgetItem(procs, {QStringLiteral("…")});

    auto* funcs = makeItem(dbItem, tr("Functions"), FunctionsFolder, db);
    new QTreeWidgetItem(funcs, {QStringLiteral("…")});
}

void SchemaTree::loadTablesFolder(QTreeWidgetItem* folder)
{
    qDeleteAll(folder->takeChildren());
    const QString db = folder->data(0, RolePayload).toString();

    QSqlQuery q(*m_db);
    q.prepare("SELECT TABLE_NAME FROM information_schema.TABLES "
              "WHERE TABLE_SCHEMA=? AND TABLE_TYPE='BASE TABLE' ORDER BY TABLE_NAME");
    q.addBindValue(db);
    if (!q.exec())
        return;
    while (q.next()) {
        const QString name = q.value(0).toString();
        auto* it           = makeItem(folder, name, TableNode, db + "." + name);
        new QTreeWidgetItem(it, {QStringLiteral("…")});
    }
}

void SchemaTree::loadViewsFolder(QTreeWidgetItem* folder)
{
    qDeleteAll(folder->takeChildren());
    const QString db = folder->data(0, RolePayload).toString();

    QSqlQuery q(*m_db);
    q.prepare("SELECT TABLE_NAME FROM information_schema.TABLES "
              "WHERE TABLE_SCHEMA=? AND TABLE_TYPE='VIEW' ORDER BY TABLE_NAME");
    q.addBindValue(db);
    if (!q.exec())
        return;
    while (q.next()) {
        const QString name = q.value(0).toString();
        auto* it           = makeItem(folder, name, ViewNode, db + "." + name);
        new QTreeWidgetItem(it, {QStringLiteral("…")});
    }
}

void SchemaTree::loadRoutines(QTreeWidgetItem* folder, const QString& type)
{
    qDeleteAll(folder->takeChildren());
    const QString db = folder->data(0, RolePayload).toString();

    QSqlQuery q(*m_db);
    q.prepare("SELECT ROUTINE_NAME FROM information_schema.ROUTINES "
              "WHERE ROUTINE_SCHEMA=? AND ROUTINE_TYPE=? ORDER BY ROUTINE_NAME");
    q.addBindValue(db);
    q.addBindValue(type);
    if (!q.exec())
        return;
    while (q.next()) {
        const QString name = q.value(0).toString();
        makeItem(folder, name, type == "PROCEDURE" ? ProcedureNode : FunctionNode, db + "." + name);
    }
}

void SchemaTree::loadColumns(QTreeWidgetItem* tableItem)
{
    qDeleteAll(tableItem->takeChildren());
    const QString payload = tableItem->data(0, RolePayload).toString();
    const int dot         = payload.indexOf('.');
    if (dot < 0)
        return;
    const QString db    = payload.left(dot);
    const QString table = payload.mid(dot + 1);

    QSqlQuery q(*m_db);
    q.prepare("SELECT COLUMN_NAME, COLUMN_TYPE, IS_NULLABLE, COLUMN_KEY "
              "FROM information_schema.COLUMNS "
              "WHERE TABLE_SCHEMA=? AND TABLE_NAME=? ORDER BY ORDINAL_POSITION");
    q.addBindValue(db);
    q.addBindValue(table);
    if (!q.exec())
        return;
    while (q.next()) {
        const QString name     = q.value(0).toString();
        const QString type     = q.value(1).toString();
        const QString nullable = q.value(2).toString();
        const QString key      = q.value(3).toString();
        QString label          = QStringLiteral("%1  :  %2").arg(name, type);
        if (key == "PRI")
            label += QStringLiteral("  [PK]");
        else if (key == "UNI")
            label += QStringLiteral("  [UQ]");
        else if (key == "MUL")
            label += QStringLiteral("  [IX]");
        if (nullable == "NO")
            label += QStringLiteral("  NOT NULL");
        makeItem(tableItem, label, ColumnNode, name);
    }
}

void SchemaTree::onItemActivated(QTreeWidgetItem* item, int)
{
    if (!item)
        return;
    const int kind        = item->data(0, RoleKind).toInt();
    const QString payload = item->data(0, RolePayload).toString();

    switch (kind) {
    case DatabaseNode: {
        const QString db = item->data(0, RoleDbName).toString();
        emit sqlFragmentActivated(QStringLiteral("USE `%1`;\n").arg(db));
        break;
    }
    case TableNode:
    case ViewNode: {
        const int dot = payload.indexOf('.');
        if (dot < 0)
            break;
        const QString db    = payload.left(dot);
        const QString table = payload.mid(dot + 1);
        // No LIMIT here — applyRowLimit() will append one at execution time
        // based on the toolbar spinbox.
        emit sqlFragmentActivated(
            QStringLiteral("SELECT * FROM `%1`.`%2`;\n").arg(db, table));
        break;
    }
    case ProcedureNode:
    case FunctionNode: {
        const int dot       = payload.indexOf('.');
        const QString name  = dot < 0 ? payload : payload.mid(dot + 1);
        emit sqlFragmentActivated(QStringLiteral("`%1`(").arg(name));
        break;
    }
    case ColumnNode: {
        emit sqlFragmentActivated(QStringLiteral("`%1`").arg(payload));
        break;
    }
    default: break;
    }
}
