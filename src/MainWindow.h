// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QMainWindow>

#include "ConnectionInfo.h"

class QTabWidget;
class ConnectionsTab;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void openConnection(const ConnectionInfo& info);
    void closeTab(int index);
    void openPreferences();

private:
    void buildMenuBar();

private:
    QTabWidget*     m_tabs       = nullptr;
    ConnectionsTab* m_connections = nullptr;
};
