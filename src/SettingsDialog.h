// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QDialog>
#include <QFont>

class QCheckBox;
class QLabel;
class QPushButton;
class QSpinBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);

private slots:
    void applyAndAccept();

private:
    struct FontRow {
        QFont        font;
        QLabel*      nameLabel = nullptr;
        QLabel*      sample    = nullptr;
        QPushButton* button    = nullptr;
    };

    void addFontRow(class QFormLayout* form, const QString& label, FontRow& row);
    void pickFont(FontRow& row);
    void updateSample(FontRow& row) const;

    FontRow m_editor;
    FontRow m_grid;
    FontRow m_gridHeader;
    FontRow m_log;

    QCheckBox* m_localeBox    = nullptr;
    QCheckBox* m_autoFitBox   = nullptr;
    QSpinBox*  m_maxColSpin   = nullptr;
    QCheckBox* m_wrapBox      = nullptr;
    QSpinBox*  m_maxRowSpin   = nullptr;
};
