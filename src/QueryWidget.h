// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QModelIndex>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QWidget>

class QAction;
class QSqlDatabase;
class QPlainTextEdit;
class QTableView;
class QSqlQueryModel;
class QToolBar;
class QSplitter;
class QLabel;
class QSpinBox;
class QTimer;
class ConnectionTab;

namespace QueryWidgetInternals { struct QueryResult; }
template <typename T> class QFutureWatcher;

class QueryWidget : public QWidget
{
    Q_OBJECT
public:
    explicit QueryWidget(QSqlDatabase* db, int connectionId,
                         ConnectionTab* owner, QWidget* parent = nullptr);
    ~QueryWidget() override;

    void insertText(const QString& s);
    void setText(const QString& s);

    bool isRunning() const { return m_running; }

public slots:
    void execute();
    void cancel();
    void validate();

private slots:
    void applyFonts();
    void applyGridSettings();
    void onGridContextMenu(const QPoint& pos);
    void onQueryFinished();
    void onUiTick();

private:
    void    runQuery(const QString& userSql, bool addToHistory);
    void    startQuery(const QString& execSql, const QString& userSql, bool addToHistory);
    void    setRunningUi(bool running);
    QString formatDuration(qint64 ms) const;
    void    detectEditability();
    QString pkWhereForRow(int row) const;
    void    copyCell(const QModelIndex& idx);
    void    copyRow(int row);
    void    copyAllRows();
    void    showValueDialog(const QModelIndex& idx);
    void    showHexDialog(const QModelIndex& idx);
    void    editCellValue(const QModelIndex& idx);
    void    setCellNull(const QModelIndex& idx);
    void    deleteRowAt(int row);
    void    confirmAndExecuteWrite(const QString& sql);

    QString textToRun() const;
    void    appendLog(const QString& line);
    void    clearValidationError();
    void    showValidationError(const QString& message, int startOffset, int length);

    QSqlDatabase*   m_db = nullptr;
    int             m_connectionId = -1;
    ConnectionTab*  m_owner = nullptr;

    bool                                              m_running = false;
    bool                                              m_pendingAddHistory = false;
    QString                                           m_pendingSql;
    QElapsedTimer                                     m_runTimer;
    QSqlQuery                                         m_workerQuery; // filled by worker, consumed in onQueryFinished
    QFutureWatcher<QueryWidgetInternals::QueryResult>* m_watcher = nullptr;

    QSplitter*       m_split          = nullptr;
    QPlainTextEdit*  m_editor         = nullptr;
    QLabel*          m_errorLabel     = nullptr;
    QTableView*      m_grid           = nullptr;
    QPlainTextEdit*  m_log            = nullptr;
    QSqlQueryModel*  m_model          = nullptr;
    QToolBar*        m_toolbar        = nullptr;
    QSpinBox*        m_limitSpin      = nullptr;
    QTimer*          m_validateTimer  = nullptr;
    QTimer*          m_uiTickTimer    = nullptr;
    QAction*         m_runAct         = nullptr;

    QString             m_lastSql;
    QString             m_editSchema;
    QString             m_editTable;
    QStringList         m_pkCols;
    QHash<QString, int> m_pkToCol;
};
