// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QDialog>

#include "ConnectionInfo.h"

class QLineEdit;
class QSpinBox;
class QCheckBox;

class ConnectionDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ConnectionDialog(const ConnectionInfo& info, QWidget* parent = nullptr);

    ConnectionInfo info() const;

private slots:
    void onTest();

private:
    int        m_id = -1;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_host = nullptr;
    QSpinBox*  m_port = nullptr;
    QLineEdit* m_user = nullptr;
    QLineEdit* m_password = nullptr;
    QCheckBox* m_savePassword = nullptr;
    QLineEdit* m_database = nullptr;
};
