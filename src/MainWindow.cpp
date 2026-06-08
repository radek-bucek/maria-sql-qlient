// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QKeySequence>
#include <QMenuBar>
#include <QTabBar>
#include <QTabWidget>

#include "ConnectionTab.h"
#include "ConnectionsTab.h"
#include "SettingsDialog.h"

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Maria SQL Qlient"));

    buildMenuBar();

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    setCentralWidget(m_tabs);

    m_connections = new ConnectionsTab(this);
    int idx       = m_tabs->addTab(m_connections, tr("Connections"));

    if (auto* bar = m_tabs->tabBar()) {
        bar->setTabButton(idx, QTabBar::RightSide, nullptr);
        bar->setTabButton(idx, QTabBar::LeftSide, nullptr);
    }

    connect(m_connections, &ConnectionsTab::openConnection,
            this, &MainWindow::openConnection);
    connect(m_tabs, &QTabWidget::tabCloseRequested,
            this, &MainWindow::closeTab);
}

void MainWindow::openConnection(const ConnectionInfo& info)
{
    auto* tab = new ConnectionTab(info, this);

    QString label = info.name.isEmpty()
                        ? QStringLiteral("%1@%2").arg(info.user, info.host)
                        : info.name;

    int idx = m_tabs->addTab(tab, label);
    m_tabs->setCurrentIndex(idx);
}

void MainWindow::closeTab(int index)
{
    QWidget* w = m_tabs->widget(index);
    if (!w || w == m_connections)
        return;
    m_tabs->removeTab(index);
    w->deleteLater();
}

void MainWindow::buildMenuBar()
{
    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    auto* actQuit  = fileMenu->addAction(tr("E&xit"));
    actQuit->setShortcut(QKeySequence::Quit);
    actQuit->setMenuRole(QAction::QuitRole);
    connect(actQuit, &QAction::triggered, qApp, &QApplication::closeAllWindows);

    auto* editMenu = menuBar()->addMenu(tr("&Edit"));
    auto* actPrefs = editMenu->addAction(tr("&Preferences..."));
    actPrefs->setShortcut(QKeySequence(QKeySequence::Preferences));
    actPrefs->setMenuRole(QAction::PreferencesRole);
    connect(actPrefs, &QAction::triggered, this, &MainWindow::openPreferences);
}

void MainWindow::openPreferences()
{
    SettingsDialog dlg(this);
    dlg.exec();
}
