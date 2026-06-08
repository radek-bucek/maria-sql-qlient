// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "ConnectionsTab.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include "ConnectionDialog.h"
#include "Storage.h"

namespace {

// Modal password prompt with a "hold to reveal" eye button.
// Returns the entered password, or null QString on cancel.
QString askPassword(QWidget* parent, const QString& title, const QString& label)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);

    auto* lbl   = new QLabel(label, &dlg);
    auto* input = new QLineEdit(&dlg);
    input->setEchoMode(QLineEdit::Password);
    input->setMinimumWidth(260);

    auto* showBtn = new QToolButton(&dlg);
    showBtn->setText(QStringLiteral("👁"));
    showBtn->setAutoRaise(true);
    showBtn->setCursor(Qt::PointingHandCursor);
    showBtn->setToolTip(QObject::tr("Hold to reveal the password"));
    QObject::connect(showBtn, &QToolButton::pressed, &dlg,
                     [input] { input->setEchoMode(QLineEdit::Normal); });
    QObject::connect(showBtn, &QToolButton::released, &dlg,
                     [input] { input->setEchoMode(QLineEdit::Password); });

    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    row->addWidget(input, 1);
    row->addWidget(showBtn);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(lbl);
    lay->addLayout(row);
    lay->addWidget(btns);

    input->setFocus();
    if (dlg.exec() != QDialog::Accepted)
        return {};
    return input->text();
}

} // namespace

ConnectionsTab::ConnectionsTab(QWidget* parent)
    : QWidget(parent)
{
    m_list = new QListWidget(this);
    m_list->setAlternatingRowColors(true);

    m_btnNew     = new QPushButton(tr("New..."), this);
    m_btnEdit    = new QPushButton(tr("Edit..."), this);
    m_btnDel     = new QPushButton(tr("Delete"), this);
    m_btnConnect = new QPushButton(tr("Connect"), this);
    m_btnConnect->setDefault(true);

    auto* btnRow = new QHBoxLayout;
    btnRow->addWidget(m_btnNew);
    btnRow->addWidget(m_btnEdit);
    btnRow->addWidget(m_btnDel);
    btnRow->addStretch(1);
    btnRow->addWidget(m_btnConnect);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(3, 0, 3, 3);
    root->addWidget(m_list, 1);
    root->addLayout(btnRow);

    connect(m_btnNew,     &QPushButton::clicked, this, &ConnectionsTab::onNew);
    connect(m_btnEdit,    &QPushButton::clicked, this, &ConnectionsTab::onEdit);
    connect(m_btnDel,     &QPushButton::clicked, this, &ConnectionsTab::onDelete);
    connect(m_btnConnect, &QPushButton::clicked, this, &ConnectionsTab::onConnect);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &ConnectionsTab::onItemDoubleClicked);
    connect(&Storage::instance(), &Storage::connectionsChanged, this, &ConnectionsTab::reload);

    reload();
}

void ConnectionsTab::reload()
{
    m_list->clear();
    const auto list = Storage::instance().connections();
    for (const auto& c : list) {
        auto* item = new QListWidgetItem(
            QStringLiteral("%1   —   %2@%3:%4")
                .arg(c.name, c.user, c.host)
                .arg(c.port));
        item->setData(Qt::UserRole, c.id);
        m_list->addItem(item);
    }
}

ConnectionInfo ConnectionsTab::selectedInfo() const
{
    auto* item = m_list->currentItem();
    if (!item)
        return {};
    int id = item->data(Qt::UserRole).toInt();
    for (const auto& c : Storage::instance().connections())
        if (c.id == id)
            return c;
    return {};
}

void ConnectionsTab::onNew()
{
    ConnectionInfo info;
    ConnectionDialog dlg(info, this);
    if (dlg.exec() == QDialog::Accepted) {
        Storage::instance().addConnection(dlg.info());
    }
}

void ConnectionsTab::onEdit()
{
    ConnectionInfo info = selectedInfo();
    if (info.id < 0)
        return;
    ConnectionDialog dlg(info, this);
    if (dlg.exec() == QDialog::Accepted) {
        Storage::instance().updateConnection(dlg.info());
    }
}

void ConnectionsTab::onDelete()
{
    ConnectionInfo info = selectedInfo();
    if (info.id < 0)
        return;
    if (QMessageBox::question(this, tr("Delete connection"),
                              tr("Really delete connection '%1'?").arg(info.name))
        == QMessageBox::Yes) {
        Storage::instance().removeConnection(info.id);
    }
}

void ConnectionsTab::onConnect()
{
    ConnectionInfo info = selectedInfo();
    if (info.id < 0)
        return;
    if (!info.savePassword || info.password.isEmpty()) {
        const QString pwd = askPassword(this, tr("Password"),
                                        tr("Password for %1@%2:").arg(info.user, info.host));
        if (pwd.isNull())
            return;
        info.password = pwd;
    }
    emit openConnection(info);
}

void ConnectionsTab::onItemDoubleClicked(QListWidgetItem*)
{
    onConnect();
}
