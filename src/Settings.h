// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QFont>
#include <QLocale>
#include <QObject>

class Settings : public QObject
{
    Q_OBJECT
public:
    static Settings& instance();

    QFont queryEditorFont() const     { return m_queryEditor; }
    QFont resultGridFont() const      { return m_resultGrid; }
    QFont resultGridHeaderFont() const{ return m_resultGridHeader; }
    QFont logFont() const             { return m_log; }

    void setQueryEditorFont(const QFont& f);
    void setResultGridFont(const QFont& f);
    void setResultGridHeaderFont(const QFont& f);
    void setLogFont(const QFont& f);

    // Grid display options
    bool useEnUsLocale() const   { return m_useEnUsLocale; }
    bool autoFitColumns() const  { return m_autoFitColumns; }
    int  maxColumnWidth() const  { return m_maxColumnWidth; }
    bool wordWrap() const        { return m_wordWrap; }
    int  maxRowHeight() const    { return m_maxRowHeight; }
    int  rowLimit() const        { return m_rowLimit; } // 0 = no limit

    void setUseEnUsLocale(bool v);
    void setAutoFitColumns(bool v);
    void setMaxColumnWidth(int v);
    void setWordWrap(bool v);
    void setMaxRowHeight(int v);
    void setRowLimit(int v);

    QLocale displayLocale() const;

signals:
    void fontsChanged();
    void gridSettingsChanged();

private:
    Settings();
    void load();
    void save() const;

    QFont m_queryEditor;
    QFont m_resultGrid;
    QFont m_resultGridHeader;
    QFont m_log;

    bool m_useEnUsLocale  = false;
    bool m_autoFitColumns = true;
    int  m_maxColumnWidth = 400;
    bool m_wordWrap       = false;
    int  m_maxRowHeight   = 120;
    int  m_rowLimit       = 1000;
};
