// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "Settings.h"

#include <QFontDatabase>
#include <QSettings>

namespace {
constexpr auto kKeyEditor          = "fonts/queryEditor";
constexpr auto kKeyGrid            = "fonts/resultGrid";
constexpr auto kKeyGridHeader      = "fonts/resultGridHeader";
constexpr auto kKeyLog             = "fonts/log";
constexpr auto kKeyUseEnUsLocale   = "display/useEnUsLocale";
constexpr auto kKeyAutoFitColumns  = "grid/autoFit";
constexpr auto kKeyMaxColumnWidth  = "grid/maxColumnWidth";
constexpr auto kKeyWordWrap        = "grid/wordWrap";
constexpr auto kKeyMaxRowHeight    = "grid/maxRowHeight";
constexpr auto kKeyRowLimit        = "grid/rowLimit";
}

Settings& Settings::instance()
{
    static Settings s;
    return s;
}

Settings::Settings()
{
    load();
}

void Settings::load()
{
    QSettings s;
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const QFont app  = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    QFont appBold    = app;
    appBold.setBold(true);

    m_queryEditor      = s.value(kKeyEditor, mono).value<QFont>();
    m_resultGrid       = s.value(kKeyGrid, app).value<QFont>();
    m_resultGridHeader = s.value(kKeyGridHeader, appBold).value<QFont>();
    m_log              = s.value(kKeyLog, mono).value<QFont>();

    m_useEnUsLocale  = s.value(kKeyUseEnUsLocale,  false).toBool();
    m_autoFitColumns = s.value(kKeyAutoFitColumns, true).toBool();
    m_maxColumnWidth = s.value(kKeyMaxColumnWidth, 400).toInt();
    m_wordWrap       = s.value(kKeyWordWrap,       false).toBool();
    m_maxRowHeight   = s.value(kKeyMaxRowHeight,   120).toInt();
    m_rowLimit       = s.value(kKeyRowLimit,       1000).toInt();
}

void Settings::save() const
{
    QSettings s;
    s.setValue(kKeyEditor,     m_queryEditor);
    s.setValue(kKeyGrid,       m_resultGrid);
    s.setValue(kKeyGridHeader, m_resultGridHeader);
    s.setValue(kKeyLog,        m_log);

    s.setValue(kKeyUseEnUsLocale,  m_useEnUsLocale);
    s.setValue(kKeyAutoFitColumns, m_autoFitColumns);
    s.setValue(kKeyMaxColumnWidth, m_maxColumnWidth);
    s.setValue(kKeyWordWrap,       m_wordWrap);
    s.setValue(kKeyMaxRowHeight,   m_maxRowHeight);
    s.setValue(kKeyRowLimit,       m_rowLimit);
}

void Settings::setQueryEditorFont(const QFont& f)
{
    if (m_queryEditor == f)
        return;
    m_queryEditor = f;
    save();
    emit fontsChanged();
}

void Settings::setResultGridFont(const QFont& f)
{
    if (m_resultGrid == f)
        return;
    m_resultGrid = f;
    save();
    emit fontsChanged();
}

void Settings::setResultGridHeaderFont(const QFont& f)
{
    if (m_resultGridHeader == f)
        return;
    m_resultGridHeader = f;
    save();
    emit fontsChanged();
}

void Settings::setLogFont(const QFont& f)
{
    if (m_log == f)
        return;
    m_log = f;
    save();
    emit fontsChanged();
}

QLocale Settings::displayLocale() const
{
    if (m_useEnUsLocale)
        return QLocale(QLocale::English, QLocale::UnitedStates);
    return QLocale::system();
}

void Settings::setUseEnUsLocale(bool v)
{
    if (m_useEnUsLocale == v)
        return;
    m_useEnUsLocale = v;
    save();
    emit gridSettingsChanged();
}

void Settings::setAutoFitColumns(bool v)
{
    if (m_autoFitColumns == v)
        return;
    m_autoFitColumns = v;
    save();
    emit gridSettingsChanged();
}

void Settings::setMaxColumnWidth(int v)
{
    if (m_maxColumnWidth == v)
        return;
    m_maxColumnWidth = v;
    save();
    emit gridSettingsChanged();
}

void Settings::setWordWrap(bool v)
{
    if (m_wordWrap == v)
        return;
    m_wordWrap = v;
    save();
    emit gridSettingsChanged();
}

void Settings::setMaxRowHeight(int v)
{
    if (m_maxRowHeight == v)
        return;
    m_maxRowHeight = v;
    save();
    emit gridSettingsChanged();
}

void Settings::setRowLimit(int v)
{
    if (m_rowLimit == v)
        return;
    m_rowLimit = v;
    save();
    emit gridSettingsChanged();
}
