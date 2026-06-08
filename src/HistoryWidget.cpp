// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "HistoryWidget.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "Storage.h"

namespace {
constexpr int RoleFullQuery = Qt::UserRole + 1;
constexpr int RoleId        = Qt::UserRole + 2;
constexpr int kDebounceMs   = 500;
}

HistoryWidget::HistoryWidget(int connectionId, QWidget* parent)
    : QWidget(parent), m_connectionId(connectionId)
{
    auto* title      = new QLabel(tr("Query history"), this);
    auto* refreshBtn = new QPushButton(tr("Refresh"), this);

    auto* head = new QHBoxLayout;
    head->addWidget(title);
    head->addStretch(1);
    head->addWidget(refreshBtn);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search..."));
    m_search->setClearButtonEnabled(true);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(kDebounceMs);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(1);
    m_tree->setAlternatingRowColors(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 4, 0, 0);
    root->addLayout(head);
    root->addWidget(m_search);
    root->addWidget(m_tree, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &HistoryWidget::refresh);
    connect(m_tree, &QTreeWidget::itemActivated, this, &HistoryWidget::onItemActivated);
    connect(m_tree, &QWidget::customContextMenuRequested,
            this, &HistoryWidget::onContextMenu);
    connect(&Storage::instance(), &Storage::historyChanged, this, &HistoryWidget::onHistoryChanged);
    connect(m_search, &QLineEdit::textChanged, this, &HistoryWidget::onSearchTextChanged);
    connect(m_debounce, &QTimer::timeout, this, &HistoryWidget::applyFilter);

    refresh();
}

void HistoryWidget::onHistoryChanged(int connectionId)
{
    if (connectionId == m_connectionId)
        refresh();
}

void HistoryWidget::refresh()
{
    if (m_connectionId < 0) {
        m_entries.clear();
        rebuild();
        return;
    }
    m_entries = Storage::instance().history(m_connectionId);
    rebuild();
}

void HistoryWidget::onSearchTextChanged(const QString& text)
{
    // The clear button (or any manual emptying) resets the filter instantly,
    // without waiting for the debounce.
    if (text.isEmpty()) {
        m_debounce->stop();
        if (!m_filter.isEmpty()) {
            m_filter.clear();
            rebuild();
        }
        return;
    }
    m_debounce->start();
}

void HistoryWidget::applyFilter()
{
    const QString next = m_search->text();
    if (next == m_filter)
        return;
    m_filter = next;
    rebuild();
}

bool HistoryWidget::matches(const QString& query) const
{
    if (m_filter.isEmpty())
        return true;
    static const QRegularExpression ws(QStringLiteral("\\s+"));
    const QStringList tokens = m_filter.split(ws, Qt::SkipEmptyParts);
    for (const QString& t : tokens) {
        if (!query.contains(t, Qt::CaseInsensitive))
            return false;
    }
    return true;
}

void HistoryWidget::rebuild()
{
    m_tree->clear();

    QHash<QString, QTreeWidgetItem*> byDate;
    for (const auto& e : m_entries) {
        if (!matches(e.query))
            continue;

        const QString    day    = e.ts.toString("yyyy-MM-dd");
        QTreeWidgetItem* parent = byDate.value(day);
        if (!parent) {
            parent = new QTreeWidgetItem(m_tree, {day});
            QFont f = parent->font(0);
            f.setBold(true);
            parent->setFont(0, f);
            parent->setExpanded(true);
            byDate.insert(day, parent);
        }

        QString shortText = e.query.simplified();
        if (shortText.size() > 200)
            shortText = shortText.left(200) + QStringLiteral("…");

        const QString label = QStringLiteral("%1   %2").arg(e.ts.toString("HH:mm:ss"), shortText);

        auto* it = new QTreeWidgetItem(parent, {label});
        it->setData(0, RoleFullQuery, e.query);
        it->setData(0, RoleId, QVariant::fromValue(e.id));
        it->setToolTip(0, e.query);
    }
}

void HistoryWidget::onContextMenu(const QPoint& pos)
{
    QTreeWidgetItem* item = m_tree->itemAt(pos);
    if (!item)
        return;

    const QVariant idVar      = item->data(0, RoleId);
    const bool     isQueryRow = idVar.isValid();
    const bool     isDayGroup = !isQueryRow && item->parent() == nullptr;
    if (!isQueryRow && !isDayGroup)
        return;

    QMenu menu(this);
    QAction* actDel = menu.addAction(tr("Remove from history"));
    QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (chosen != actDel)
        return;

    if (isQueryRow) {
        Storage::instance().removeHistory(idVar.toLongLong());
        return;
    }

    // Day group: ask first because it is a bulk delete.
    const QString day   = item->text(0);
    const int     count = item->childCount();
    const auto r = QMessageBox::question(
        this, tr("Remove from history"),
        tr("Remove all %1 entries from %2?").arg(count).arg(day),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (r != QMessageBox::Yes)
        return;
    Storage::instance().removeHistoryByDay(m_connectionId, day);
}

void HistoryWidget::onItemActivated(QTreeWidgetItem* item, int)
{
    if (!item)
        return;
    const QString sql = item->data(0, RoleFullQuery).toString();
    if (!sql.isEmpty())
        emit useQuery(sql);
}
