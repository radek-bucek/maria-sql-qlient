// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QWidget>

#include "ConnectionInfo.h"

class QListWidget;
class QListWidgetItem;
class QPushButton;

class ConnectionsTab : public QWidget
{
    Q_OBJECT
public:
    explicit ConnectionsTab(QWidget* parent = nullptr);

signals:
    void openConnection(const ConnectionInfo& info);

private slots:
    void reload();
    void onNew();
    void onEdit();
    void onDelete();
    void onConnect();
    void onItemDoubleClicked(QListWidgetItem* item);

private:
    ConnectionInfo selectedInfo() const;

    QListWidget* m_list      = nullptr;
    QPushButton* m_btnNew    = nullptr;
    QPushButton* m_btnEdit   = nullptr;
    QPushButton* m_btnDel    = nullptr;
    QPushButton* m_btnConnect = nullptr;
};
