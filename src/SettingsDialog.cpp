// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "SettingsDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFontDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "Settings.h"

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));
    setMinimumWidth(520);

    m_editor.font     = Settings::instance().queryEditorFont();
    m_grid.font       = Settings::instance().resultGridFont();
    m_gridHeader.font = Settings::instance().resultGridHeaderFont();
    m_log.font        = Settings::instance().logFont();

    auto* fontsGroup = new QGroupBox(tr("Fonts"), this);
    auto* form       = new QFormLayout(fontsGroup);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    addFontRow(form, tr("Query editor:"),       m_editor);
    addFontRow(form, tr("Result grid:"),        m_grid);
    addFontRow(form, tr("Result grid header:"), m_gridHeader);
    addFontRow(form, tr("Results log:"),        m_log);

    auto* gridGroup = new QGroupBox(tr("Grid"), this);
    auto* gridForm  = new QFormLayout(gridGroup);
    gridForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    const Settings& s = Settings::instance();

    m_localeBox = new QCheckBox(tr("Use English (US) value formatting"), gridGroup);
    m_localeBox->setChecked(s.useEnUsLocale());
    gridForm->addRow(QString(), m_localeBox);

    m_autoFitBox = new QCheckBox(tr("Auto-fit column widths"), gridGroup);
    m_autoFitBox->setChecked(s.autoFitColumns());
    gridForm->addRow(QString(), m_autoFitBox);

    m_maxColSpin = new QSpinBox(gridGroup);
    m_maxColSpin->setRange(50, 4000);
    m_maxColSpin->setSingleStep(50);
    m_maxColSpin->setSuffix(tr(" px"));
    m_maxColSpin->setValue(s.maxColumnWidth());
    m_maxColSpin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_maxColSpin->setEnabled(s.autoFitColumns());
    connect(m_autoFitBox, &QCheckBox::toggled, m_maxColSpin, &QWidget::setEnabled);
    gridForm->addRow(tr("Max column width:"), m_maxColSpin);

    m_wrapBox = new QCheckBox(tr("Word-wrap long values"), gridGroup);
    m_wrapBox->setChecked(s.wordWrap());
    gridForm->addRow(QString(), m_wrapBox);

    m_maxRowSpin = new QSpinBox(gridGroup);
    m_maxRowSpin->setRange(20, 1000);
    m_maxRowSpin->setSingleStep(10);
    m_maxRowSpin->setSuffix(tr(" px"));
    m_maxRowSpin->setValue(s.maxRowHeight());
    m_maxRowSpin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_maxRowSpin->setEnabled(s.wordWrap());
    connect(m_wrapBox, &QCheckBox::toggled, m_maxRowSpin, &QWidget::setEnabled);
    gridForm->addRow(tr("Max row height:"), m_maxRowSpin);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::applyAndAccept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* root = new QVBoxLayout(this);
    root->addWidget(fontsGroup);
    root->addWidget(gridGroup);
    root->addWidget(buttons);
}

void SettingsDialog::addFontRow(QFormLayout* form, const QString& label, FontRow& row)
{
    row.nameLabel = new QLabel(this);

    row.sample = new QLabel(this);
    row.sample->setFrameShape(QFrame::StyledPanel);
    row.sample->setMinimumWidth(260);
    row.sample->setTextInteractionFlags(Qt::TextSelectableByMouse);

    row.button = new QPushButton(tr("Choose..."), this);

    auto* stack = new QVBoxLayout;
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(2);
    stack->addWidget(row.nameLabel);
    stack->addWidget(row.sample);

    auto* line = new QHBoxLayout;
    line->addLayout(stack, 1);
    line->addWidget(row.button, 0, Qt::AlignVCenter);
    form->addRow(label, line);

    updateSample(row);
    connect(row.button, &QPushButton::clicked, this, [this, &row] { pickFont(row); });
}

void SettingsDialog::updateSample(FontRow& row) const
{
    const int sz = row.font.pointSize() > 0 ? row.font.pointSize() : row.font.pixelSize();
    row.nameLabel->setText(QStringLiteral("%1, %2 pt").arg(row.font.family()).arg(sz));
    row.sample->setFont(row.font);
    row.sample->setText(QStringLiteral("AaBbYy 0123"));
}

void SettingsDialog::pickFont(FontRow& row)
{
    bool ok = false;
    const QFont chosen = QFontDialog::getFont(&ok, row.font, this, tr("Select font"));
    if (!ok)
        return;
    row.font = chosen;
    updateSample(row);
}

void SettingsDialog::applyAndAccept()
{
    Settings& s = Settings::instance();
    s.setQueryEditorFont(m_editor.font);
    s.setResultGridFont(m_grid.font);
    s.setResultGridHeaderFont(m_gridHeader.font);
    s.setLogFont(m_log.font);

    s.setUseEnUsLocale(m_localeBox->isChecked());
    s.setAutoFitColumns(m_autoFitBox->isChecked());
    s.setMaxColumnWidth(m_maxColSpin->value());
    s.setWordWrap(m_wrapBox->isChecked());
    s.setMaxRowHeight(m_maxRowSpin->value());

    accept();
}
