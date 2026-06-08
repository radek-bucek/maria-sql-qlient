// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include "Storage.h"

class QTreeWidget;
class QTreeWidgetItem;
class QLineEdit;
class QTimer;

class HistoryWidget : public QWidget
{
    Q_OBJECT
public:
    explicit HistoryWidget(int connectionId, QWidget* parent = nullptr);

signals:
    void useQuery(const QString& sql);

public slots:
    void refresh();

private slots:
    void onItemActivated(QTreeWidgetItem* item, int col);
    void onHistoryChanged(int connectionId);
    void onSearchTextChanged(const QString& text);
    void applyFilter();
    void onContextMenu(const QPoint& pos);

private:
    void rebuild();
    bool matches(const QString& query) const;

    int                          m_connectionId = -1;
    QLineEdit*                   m_search       = nullptr;
    QTimer*                      m_debounce     = nullptr;
    QString                      m_filter;
    QList<Storage::HistoryEntry> m_entries;
    QTreeWidget*                 m_tree = nullptr;
};
