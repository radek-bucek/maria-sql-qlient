// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "ConnectionDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QUuid>
#include <QVBoxLayout>

ConnectionDialog::ConnectionDialog(const ConnectionInfo& info, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(info.id < 0 ? tr("New connection") : tr("Edit connection"));
    setMinimumWidth(420);

    m_id = info.id;

    m_name     = new QLineEdit(info.name, this);
    m_host     = new QLineEdit(info.host, this);
    m_port     = new QSpinBox(this);
    m_port->setRange(1, 65535);
    m_port->setValue(info.port);
    m_user     = new QLineEdit(info.user, this);
    m_password = new QLineEdit(info.password, this);
    m_password->setEchoMode(QLineEdit::Password);

    auto* showBtn = new QToolButton(this);
    showBtn->setText(QStringLiteral("👁"));
    showBtn->setAutoRaise(true);
    showBtn->setCursor(Qt::PointingHandCursor);
    showBtn->setToolTip(tr("Hold to reveal the password"));
    connect(showBtn, &QToolButton::pressed, this,
            [this] { m_password->setEchoMode(QLineEdit::Normal); });
    connect(showBtn, &QToolButton::released, this,
            [this] { m_password->setEchoMode(QLineEdit::Password); });

    auto* pwdRow = new QHBoxLayout;
    pwdRow->setContentsMargins(0, 0, 0, 0);
    pwdRow->setSpacing(4);
    pwdRow->addWidget(m_password, 1);
    pwdRow->addWidget(showBtn);

    m_savePassword = new QCheckBox(tr("Save password"), this);
    m_savePassword->setChecked(info.savePassword);
    m_database = new QLineEdit(info.defaultDatabase, this);

    auto* form = new QFormLayout;
    form->addRow(tr("Name:"), m_name);
    form->addRow(tr("Host:"), m_host);
    form->addRow(tr("Port:"), m_port);
    form->addRow(tr("User:"), m_user);
    form->addRow(tr("Password:"), pwdRow);
    form->addRow(QString(), m_savePassword);
    form->addRow(tr("Default DB:"), m_database);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* btnTest = buttons->addButton(tr("Test"), QDialogButtonBox::ActionRole);
    connect(btnTest, &QPushButton::clicked, this, &ConnectionDialog::onTest);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* root = new QVBoxLayout(this);
    root->addLayout(form);
    root->addWidget(buttons);
}

ConnectionInfo ConnectionDialog::info() const
{
    ConnectionInfo c;
    c.id              = m_id;
    c.name            = m_name->text().trimmed();
    c.host            = m_host->text().trimmed();
    c.port            = m_port->value();
    c.user            = m_user->text().trimmed();
    c.password        = m_password->text();
    c.savePassword    = m_savePassword->isChecked();
    c.defaultDatabase = m_database->text().trimmed();
    return c;
}

void ConnectionDialog::onTest()
{
    const ConnectionInfo c = info();
    const QString connName = QStringLiteral("test-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));

    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QMYSQL", connName);
        db.setHostName(c.host);
        db.setPort(c.port);
        db.setUserName(c.user);
        db.setPassword(c.password);
        if (!c.defaultDatabase.isEmpty())
            db.setDatabaseName(c.defaultDatabase);

        if (db.open()) {
            QMessageBox::information(this, tr("Test"), tr("Connection successful."));
            db.close();
        } else {
            QMessageBox::warning(this, tr("Test"), tr("Error: %1").arg(db.lastError().text()));
        }
    }
    QSqlDatabase::removeDatabase(connName);
}
