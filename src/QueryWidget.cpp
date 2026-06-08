// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include "QueryWidget.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFuture>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QtConcurrent/QtConcurrent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QModelIndex>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlField>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlRecord>
#include <QTableView>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QVariant>

#include "ConnectionTab.h"
#include "Settings.h"
#include "Storage.h"

namespace QueryWidgetInternals {
struct QueryResult
{
    bool    ok           = false;
    QString errorText;
    qint64  elapsedMs    = 0;
    bool    wasSelect    = false;
    int     affectedRows = 0;
    // The successful SELECT's QSqlQuery is stashed on the QueryWidget itself
    // (m_workerQuery) — it can't live here because Qt 6's QSqlQuery copy ctor
    // is deprecated and QFuture<T>::result() needs T to be copy-constructible.
};
} // namespace QueryWidgetInternals
using QueryWidgetInternals::QueryResult;

namespace {

struct Stmt {
    QString text;
    int     offset;
};

// Splits `sql` on the active statement delimiter (default `;`) outside of
// string literals and comments. Honors `DELIMITER <token>` directives at the
// start of a logical line (the mysql-cli convention) — those directives are
// stripped from the output, but the rest of the text is split using the new
// delimiter from that point on. This is what lets us paste a CREATE PROCEDURE
// produced by SHOW CREATE PROCEDURE without the internal `;`s being treated
// as statement separators.
QList<Stmt> splitStatements(const QString& sql)
{
    QList<Stmt> out;
    enum State { Normal, InSingle, InDouble, InBacktick, InLineComment, InBlockComment };
    State   state       = Normal;
    int     chunkStart  = 0;
    QString delimiter   = QStringLiteral(";");
    bool    atLineStart = true;

    auto push = [&](int endExclusive) {
        if (endExclusive <= chunkStart)
            return;
        const QString chunk = sql.mid(chunkStart, endExclusive - chunkStart);
        int lead = 0;
        while (lead < chunk.size() && chunk[lead].isSpace())
            ++lead;
        const QString body = chunk.mid(lead).trimmed();
        if (!body.isEmpty())
            out.append({body, chunkStart + lead});
    };

    static const QString kDelimWord = QStringLiteral("DELIMITER");

    int i = 0;
    while (i < sql.size()) {
        // DELIMITER directive at the start of a logical line (Normal only).
        if (state == Normal && atLineStart
            && i + kDelimWord.size() < sql.size()
            && sql.mid(i, kDelimWord.size()).compare(kDelimWord, Qt::CaseInsensitive) == 0
            && sql[i + kDelimWord.size()].isSpace())
        {
            int j = i + kDelimWord.size();
            while (j < sql.size() && (sql[j] == ' ' || sql[j] == '\t'))
                ++j;
            const int delimStart = j;
            while (j < sql.size() && !sql[j].isSpace())
                ++j;
            const QString newDelim = sql.mid(delimStart, j - delimStart);
            // Swallow the rest of the line.
            while (j < sql.size() && sql[j] != '\n')
                ++j;
            if (j < sql.size())
                ++j;

            push(i);
            if (!newDelim.isEmpty())
                delimiter = newDelim;
            chunkStart  = j;
            i           = j;
            atLineStart = true;
            continue;
        }

        // Match the current (possibly multi-char) delimiter outside of strings.
        if (state == Normal && !delimiter.isEmpty()
            && sql.size() - i >= delimiter.size()
            && sql.mid(i, delimiter.size()) == delimiter)
        {
            push(i);
            chunkStart  = i + delimiter.size();
            i           = chunkStart;
            atLineStart = false;
            continue;
        }

        const QChar c  = sql[i];
        const QChar nx = (i + 1 < sql.size()) ? sql[i + 1] : QChar();
        switch (state) {
        case Normal:
            if      (c == '\'')              state = InSingle;
            else if (c == '"')               state = InDouble;
            else if (c == '`')               state = InBacktick;
            else if (c == '-' && nx == '-') { state = InLineComment;  ++i; }
            else if (c == '/' && nx == '*') { state = InBlockComment; ++i; }
            break;
        case InSingle:
            if      (c == '\\' && i + 1 < sql.size()) ++i;
            else if (c == '\'')                       state = Normal;
            break;
        case InDouble:
            if      (c == '\\' && i + 1 < sql.size()) ++i;
            else if (c == '"')                        state = Normal;
            break;
        case InBacktick:
            if (c == '`')                             state = Normal;
            break;
        case InLineComment:
            if (c == '\n')                            state = Normal;
            break;
        case InBlockComment:
            if (c == '*' && nx == '/') { state = Normal; ++i; }
            break;
        }

        if (c == QLatin1Char('\n'))
            atLineStart = true;
        else if (c != QLatin1Char(' ') && c != QLatin1Char('\t') && c != QLatin1Char('\r'))
            atLineStart = false;

        ++i;
    }
    push(sql.size());
    return out;
}

QString sqlLiteral(const QVariant& v)
{
    if (v.isNull() || !v.isValid())
        return QStringLiteral("NULL");
    switch (v.typeId()) {
    case QMetaType::Bool:
        return v.toBool() ? QStringLiteral("1") : QStringLiteral("0");
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        return v.toString();
    case QMetaType::Double:
    case QMetaType::Float:
        return QString::number(v.toDouble(), 'g', 15);
    case QMetaType::QDate:
        return QStringLiteral("'%1'").arg(v.toDate().toString(Qt::ISODate));
    case QMetaType::QDateTime:
        return QStringLiteral("'%1'").arg(v.toDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    case QMetaType::QTime:
        return QStringLiteral("'%1'").arg(v.toTime().toString(QStringLiteral("HH:mm:ss")));
    case QMetaType::QByteArray:
        return QStringLiteral("X'%1'").arg(QString::fromLatin1(v.toByteArray().toHex()));
    default: {
        QString s = v.toString();
        s.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
        s.replace(QLatin1Char('\''), QLatin1String("\\'"));
        return QStringLiteral("'%1'").arg(s);
    }
    }
}

// QSpinBox whose lineedit also accepts an empty string. The default
// implementation rejects "" as invalid input and reverts to the previous
// value when focus leaves the field, which makes "clearing the limit"
// stick only for a moment. We override validate()/valueFromText() so an
// empty line commits as 0 (and our setSpecialValueText(" ") then renders
// the field as visually blank).
class LimitSpinBox : public QSpinBox
{
public:
    using QSpinBox::QSpinBox;

    QValidator::State validate(QString& input, int& pos) const override
    {
        if (input.trimmed().isEmpty())
            return QValidator::Acceptable;
        return QSpinBox::validate(input, pos);
    }

    int valueFromText(const QString& text) const override
    {
        if (text.trimmed().isEmpty())
            return 0;
        return QSpinBox::valueFromText(text);
    }
};

// Formats fractional seconds with the column's declared precision.
// MySQL allows DATETIME(N) / TIME(N) with N=0..6. Qt's QDateTime/QTime
// internally hold only milliseconds, so for N=4..6 the trailing digits come
// from the QMYSQL driver as zeros (precision loss is in Qt itself, not
// recoverable here).
QString appendFractional(const QString& base, int msec, int precision)
{
    if (precision <= 0)
        return base;
    if (precision > 6)
        precision = 6;
    QString frac = QString::number(msec).rightJustified(3, QLatin1Char('0'));
    if (precision < 3)
        frac = frac.left(precision);
    else if (precision > 3)
        frac.append(QString(precision - 3, QLatin1Char('0')));
    return base + QLatin1Char('.') + frac;
}

// Renders a QVariant for the result grid. Dates use ISO (DB-friendly,
// locale-neutral); numbers use the given locale's grouping/decimal; BLOBs
// (QByteArray) render as uppercase space-separated hex. DATETIME/TIME use
// the column's precision from QSqlField for fractional seconds.
QString formatGridValue(const QVariant& v, const QSqlField& field, const QLocale& loc)
{
    if (v.isNull() || !v.isValid())
        return QStringLiteral("NULL");
    switch (v.typeId()) {
    case QMetaType::Bool:
        return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
        return loc.toString(v.toLongLong());
    case QMetaType::ULongLong:
        return loc.toString(v.toULongLong());
    case QMetaType::Double:
    case QMetaType::Float:
        return loc.toString(v.toDouble(), 'f', -1);
    case QMetaType::QDate:
        return v.toDate().toString(QStringLiteral("yyyy-MM-dd"));
    case QMetaType::QTime: {
        const QTime t = v.toTime();
        return appendFractional(t.toString(QStringLiteral("HH:mm:ss")),
                                t.msec(), field.precision());
    }
    case QMetaType::QDateTime: {
        const QDateTime dt = v.toDateTime();
        return appendFractional(dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                                dt.time().msec(), field.precision());
    }
    case QMetaType::QByteArray: {
        // Some MySQL columns whose data is really text (e.g. the Type/Key
        // columns in `DESC tbl`) arrive as QByteArray because the driver sees
        // a binary flag on the wire. Use a printable-text heuristic instead
        // of trusting the field type: if every byte is printable / common
        // whitespace, decode as UTF-8; otherwise render as hex.
        const QByteArray ba = v.toByteArray();
        bool textual = true;
        for (char c : ba) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (uc == '\t' || uc == '\n' || uc == '\r')
                continue;
            if (uc < 0x20 || uc == 0x7F) { // control characters → looks binary
                textual = false;
                break;
            }
            // High bytes (0x80+) may be UTF-8 multibyte; QString::fromUtf8
            // will turn invalid sequences into U+FFFD, which is still readable
            // and signals "this wasn't really clean text" without flipping the
            // entire cell to hex.
        }
        if (textual)
            return QString::fromUtf8(ba);
        return QString::fromLatin1(ba.toHex(' ').toUpper());
    }
    default:
        return v.toString();
    }
}

// Helper used by copy/view paths to render a cell the same way the grid does.
QString gridText(const QAbstractItemModel* m, int row, int col)
{
    const QVariant v = m->index(row, col).data(Qt::EditRole);
    QSqlField field;
    if (const auto* sm = qobject_cast<const QSqlQueryModel*>(m))
        field = sm->record().field(col);
    return formatGridValue(v, field, Settings::instance().displayLocale());
}

// View-side delegate. We override initStyleOption (not displayText) because
// per-column metadata (QSqlField::precision) is needed to format DATETIME(N)
// values correctly — and displayText() only sees a value+locale, no index.
class GridDisplayDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void initStyleOption(QStyleOptionViewItem* opt, const QModelIndex& idx) const override
    {
        QStyledItemDelegate::initStyleOption(opt, idx);
        const QVariant v = idx.data(Qt::EditRole);
        QSqlField field;
        if (const auto* sm = qobject_cast<const QSqlQueryModel*>(idx.model()))
            field = sm->record().field(idx.column());
        opt->text = formatGridValue(v, field, Settings::instance().displayLocale());
    }
};

QString rowAsTsv(QAbstractItemModel* m, int row, int cols)
{
    QStringList parts;
    parts.reserve(cols);
    for (int c = 0; c < cols; ++c) {
        QString s = gridText(m, row, c);
        s.replace(QLatin1Char('\t'), QLatin1Char(' '));
        s.replace(QLatin1Char('\n'), QLatin1Char(' '));
        s.replace(QLatin1Char('\r'), QLatin1Char(' '));
        parts.append(s);
    }
    return parts.join(QLatin1Char('\t'));
}

// Walks SQL ignoring contents of string literals and comments, and returns true
// iff the keyword `LIMIT` appears at the top level.
bool hasLimitClause(const QString& sql)
{
    QString buf;
    buf.reserve(sql.size());
    enum State { Normal, InSingle, InDouble, InBacktick, InLineComment, InBlockComment };
    State state = Normal;
    for (int i = 0; i < sql.size(); ++i) {
        const QChar c  = sql[i];
        const QChar nx = (i + 1 < sql.size()) ? sql[i + 1] : QChar();
        switch (state) {
        case Normal:
            if (c == '\'')                    state = InSingle;
            else if (c == '"')                state = InDouble;
            else if (c == '`')                state = InBacktick;
            else if (c == '-' && nx == '-') { state = InLineComment;  ++i; }
            else if (c == '/' && nx == '*') { state = InBlockComment; ++i; }
            else                              buf.append(c);
            break;
        case InSingle:
            if      (c == '\\' && i + 1 < sql.size()) ++i;
            else if (c == '\'')                       state = Normal;
            break;
        case InDouble:
            if      (c == '\\' && i + 1 < sql.size()) ++i;
            else if (c == '"')                        state = Normal;
            break;
        case InBacktick:
            if (c == '`')                             state = Normal;
            break;
        case InLineComment:
            if (c == '\n')                            state = Normal;
            break;
        case InBlockComment:
            if (c == '*' && nx == '/')              { state = Normal; ++i; }
            break;
        }
    }
    static const QRegularExpression re(QStringLiteral("\\blimit\\b"),
                                       QRegularExpression::CaseInsensitiveOption);
    return re.match(buf).hasMatch();
}

bool looksLikeSelect(const QString& sql)
{
    int i = 0;
    while (i < sql.size() && sql[i].isSpace())
        ++i;
    // Skip leading block comments.
    while (i + 1 < sql.size() && sql[i] == '/' && sql[i + 1] == '*') {
        i += 2;
        while (i + 1 < sql.size() && !(sql[i] == '*' && sql[i + 1] == '/'))
            ++i;
        i += 2;
        while (i < sql.size() && sql[i].isSpace())
            ++i;
    }
    QString first;
    while (i < sql.size() && sql[i].isLetter())
        first.append(sql[i++].toUpper());
    // Only statements whose MySQL grammar accepts a trailing LIMIT clause.
    // SHOW / DESC / DESCRIBE / EXPLAIN have their own grammar and would
    // syntax-error if we appended LIMIT.
    return first == QLatin1String("SELECT")
        || first == QLatin1String("WITH")
        || first == QLatin1String("VALUES")
        || first == QLatin1String("TABLE");
}

QString applyRowLimit(const QString& sql, int limit)
{
    if (limit <= 0)
        return sql;
    QString trimmed = sql.trimmed();
    if (trimmed.endsWith(QLatin1Char(';')))
        trimmed.chop(1);
    trimmed = trimmed.trimmed();
    if (trimmed.isEmpty() || !looksLikeSelect(trimmed) || hasLimitClause(trimmed))
        return sql;
    return trimmed + QStringLiteral(" LIMIT ") + QString::number(limit);
}

// Statements MySQL refuses in the prepared-statement protocol — skip validation.
bool isUnpreparable(const QString& stmt)
{
    static const QStringList kw = {
        QStringLiteral("USE"),       QStringLiteral("SET"),
        QStringLiteral("BEGIN"),     QStringLiteral("COMMIT"),
        QStringLiteral("ROLLBACK"),  QStringLiteral("START"),
        QStringLiteral("SAVEPOINT"), QStringLiteral("RELEASE"),
        QStringLiteral("LOCK"),      QStringLiteral("UNLOCK"),
    };
    int i = 0;
    while (i < stmt.size() && stmt[i].isSpace())
        ++i;
    QString first;
    while (i < stmt.size() && (stmt[i].isLetter() || stmt[i] == '_'))
        first.append(stmt[i++].toUpper());
    return kw.contains(first);
}

} // namespace

QueryWidget::QueryWidget(QSqlDatabase* db, int connectionId,
                         ConnectionTab* owner, QWidget* parent)
    : QWidget(parent), m_db(db), m_connectionId(connectionId), m_owner(owner)
{
    m_toolbar = new QToolBar(this);
    m_runAct  = m_toolbar->addAction(tr("Run"));
    m_runAct->setShortcut(QKeySequence("Ctrl+Return"));
    m_runAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    addAction(m_runAct);
    connect(m_runAct, &QAction::triggered, this, [this]() {
        if (m_running)
            cancel();
        else
            execute();
    });

    m_toolbar->addSeparator();
    m_toolbar->addWidget(new QLabel(tr("Limit:"), m_toolbar));
    auto* limitGap = new QWidget(m_toolbar);
    limitGap->setFixedWidth(3);
    m_toolbar->addWidget(limitGap);
    m_limitSpin = new LimitSpinBox(m_toolbar);
    m_limitSpin->setRange(0, 10'000'000);
    m_limitSpin->setSingleStep(100);
    m_limitSpin->setValue(Settings::instance().rowLimit());
    m_limitSpin->setSpecialValueText(QStringLiteral(" ")); // value 0 → blank field, no LIMIT applied
    m_limitSpin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(m_limitSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [](int v) { Settings::instance().setRowLimit(v); });
    m_limitSpin->setToolTip(
        tr("Maximum rows returned. Added as 'LIMIT N' if your SELECT doesn't already have one. "
           "Clear the field for no limit."));
    m_toolbar->addWidget(m_limitSpin);

    m_editor = new QPlainTextEdit(this);
    m_editor->setPlaceholderText(tr("Write your SQL query here. Ctrl+Enter = Run. "
                                    "If text is selected, only the selection is executed."));
    m_editor->setTabChangesFocus(false);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setVisible(false);
    m_errorLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_errorLabel->setStyleSheet(
        "QLabel { background:#fff1f0; color:#a8071a;"
        " padding:4px 6px; border-top:1px solid #ffa39e; }");

    auto* editorBox    = new QWidget(this);
    auto* editorLayout = new QVBoxLayout(editorBox);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(0);
    editorLayout->addWidget(m_editor, 1);
    editorLayout->addWidget(m_errorLabel);

    m_grid = new QTableView(this);
    m_grid->setAlternatingRowColors(true);
    m_grid->horizontalHeader()->setStretchLastSection(true);
    m_grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_grid->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_grid->setContextMenuPolicy(Qt::CustomContextMenu);
    m_grid->setItemDelegate(new GridDisplayDelegate(m_grid));
    connect(m_grid, &QWidget::customContextMenuRequested,
            this, &QueryWidget::onGridContextMenu);

    m_model = new QSqlQueryModel(this);
    m_grid->setModel(m_model);

    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    m_log->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_log, &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
                QMenu* menu = m_log->createStandardContextMenu();
                menu->addSeparator();
                QAction* actClear = menu->addAction(tr("Clear"));
                connect(actClear, &QAction::triggered, m_log, &QPlainTextEdit::clear);
                menu->exec(m_log->viewport()->mapToGlobal(pos));
                delete menu;
            });

    m_split = new QSplitter(Qt::Vertical, this);
    m_split->addWidget(editorBox);
    m_split->addWidget(m_grid);
    m_split->addWidget(m_log);
    m_split->setStretchFactor(0, 2);
    m_split->setStretchFactor(1, 3);
    m_split->setStretchFactor(2, 1);
    m_split->setSizes({200, 320, 100});
    m_split->setHandleWidth(3);
    m_split->setChildrenCollapsible(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(m_toolbar);
    root->addWidget(m_split, 1);

    auto* sc = new QShortcut(QKeySequence("Ctrl+Return"), this);
    sc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(sc, &QShortcut::activated, this, &QueryWidget::execute);
    auto* sc2 = new QShortcut(QKeySequence("Ctrl+Enter"), this);
    sc2->setContext(Qt::WidgetWithChildrenShortcut);
    connect(sc2, &QShortcut::activated, this, &QueryWidget::execute);

    applyFonts();
    applyGridSettings();
    connect(&Settings::instance(), &Settings::fontsChanged, this, &QueryWidget::applyFonts);
    connect(&Settings::instance(), &Settings::gridSettingsChanged,
            this, &QueryWidget::applyGridSettings);

    m_validateTimer = new QTimer(this);
    m_validateTimer->setSingleShot(true);
    m_validateTimer->setInterval(1000);
    connect(m_editor, &QPlainTextEdit::textChanged,
            m_validateTimer, qOverload<>(&QTimer::start));
    connect(m_validateTimer, &QTimer::timeout, this, &QueryWidget::validate);

    m_uiTickTimer = new QTimer(this);
    m_uiTickTimer->setInterval(100);
    connect(m_uiTickTimer, &QTimer::timeout, this, &QueryWidget::onUiTick);
}

QueryWidget::~QueryWidget()
{
    if (m_watcher && m_watcher->isRunning()) {
        // Disable the finished callback so it can't touch a half-destroyed widget,
        // ask the server to abort, then block until the worker returns.
        m_watcher->disconnect();
        if (m_owner)
            m_owner->killCurrentQuery();
        m_watcher->waitForFinished();
    }
}

void QueryWidget::clearValidationError()
{
    m_errorLabel->clear();
    m_errorLabel->setVisible(false);
    m_editor->setExtraSelections({});
}

void QueryWidget::showValidationError(const QString& message, int startOffset, int length)
{
    m_errorLabel->setText(message);
    m_errorLabel->setVisible(true);

    const int total   = m_editor->toPlainText().size();
    const int from    = qBound(0, startOffset, total);
    const int to      = qBound(from, startOffset + length, total);

    QTextEdit::ExtraSelection sel;
    QTextCharFormat fmt;
    fmt.setBackground(QColor("#fff1f0"));
    fmt.setUnderlineStyle(QTextCharFormat::WaveUnderline);
    fmt.setUnderlineColor(QColor("#cf1322"));
    sel.format = fmt;

    QTextCursor c(m_editor->document());
    c.setPosition(from);
    c.setPosition(to, QTextCursor::KeepAnchor);
    sel.cursor = c;

    m_editor->setExtraSelections({sel});
}

void QueryWidget::validate()
{
    if (m_running)
        return; // do not touch m_db while the worker thread is using it
    if (!m_db || !m_db->isOpen()) {
        clearValidationError();
        return;
    }
    const QString sql = m_editor->toPlainText();
    if (sql.trimmed().isEmpty()) {
        clearValidationError();
        return;
    }

    const QList<Stmt> statements = splitStatements(sql);
    if (statements.isEmpty()) {
        clearValidationError();
        return;
    }

    static const QRegularExpression reNear(
        QStringLiteral("near\\s+'([^']*)'\\s+at line\\s+(\\d+)"),
        QRegularExpression::CaseInsensitiveOption);

    for (const Stmt& s : statements) {
        if (isUnpreparable(s.text))
            continue;

        QSqlQuery q(*m_db);
        if (q.prepare(s.text)) {
            q.finish();
            continue;
        }

        // MySQL refuses some statements in PS protocol (error 1295). Treat as ok.
        if (q.lastError().nativeErrorCode() == QLatin1String("1295"))
            continue;

        const QString errText = q.lastError().databaseText().isEmpty()
                                    ? q.lastError().text()
                                    : q.lastError().databaseText();

        int hlOffset = s.offset;
        int hlLength = s.text.size();

        const auto m = reNear.match(errText);
        if (m.hasMatch()) {
            const QString token = m.captured(1);
            const int     line  = m.captured(2).toInt();
            int           linePos = 0;
            for (int cur = 1; cur < line && linePos >= 0; ++cur) {
                linePos = s.text.indexOf('\n', linePos);
                if (linePos >= 0)
                    ++linePos;
            }
            if (linePos < 0)
                linePos = 0;

            int idx = -1;
            if (!token.isEmpty()) {
                idx = s.text.indexOf(token, linePos);
                if (idx < 0)
                    idx = s.text.indexOf(token);
            }
            if (idx >= 0) {
                hlOffset = s.offset + idx;
                hlLength = token.size();
            }
        }

        showValidationError(errText, hlOffset, hlLength);
        return;
    }

    clearValidationError();
}

void QueryWidget::applyFonts()
{
    const Settings& s = Settings::instance();
    m_editor->setFont(s.queryEditorFont());
    m_grid->setFont(s.resultGridFont());
    if (auto* h = m_grid->horizontalHeader())
        h->setFont(s.resultGridHeaderFont());
    if (auto* v = m_grid->verticalHeader())
        v->setFont(s.resultGridHeaderFont());
    m_log->setFont(s.logFont());
}

void QueryWidget::applyGridSettings()
{
    const Settings& s = Settings::instance();

    // Mirror the persisted row-limit value to this tab's spinbox. setValue
    // no-ops if the value already matches, so this won't fire valueChanged
    // back into Settings — no recursion.
    if (m_limitSpin && m_limitSpin->value() != s.rowLimit())
        m_limitSpin->setValue(s.rowLimit());

    // Word wrap + row height
    m_grid->setWordWrap(s.wordWrap());
    if (auto* vh = m_grid->verticalHeader()) {
        vh->setSectionResizeMode(s.wordWrap() ? QHeaderView::ResizeToContents
                                              : QHeaderView::Fixed);
        vh->setMaximumSectionSize(s.wordWrap() ? s.maxRowHeight()
                                               : QWIDGETSIZE_MAX);
    }

    // Column width cap
    if (auto* hh = m_grid->horizontalHeader()) {
        hh->setMaximumSectionSize(s.autoFitColumns() ? s.maxColumnWidth()
                                                     : QWIDGETSIZE_MAX);
    }

    // Re-apply sizing to whatever's currently in the grid.
    const bool haveRows = m_model && m_model->rowCount() > 0;
    if (haveRows && s.autoFitColumns())
        m_grid->resizeColumnsToContents();
    if (haveRows && s.wordWrap())
        m_grid->resizeRowsToContents();
    // The view repaints on its own when the delegate's locale changes via
    // gridSettingsChanged → applyGridSettings; trigger an explicit repaint
    // anyway in case only the locale toggled.
    m_grid->viewport()->update();
}

void QueryWidget::insertText(const QString& s)
{
    m_editor->insertPlainText(s);
    m_editor->setFocus();
}

void QueryWidget::setText(const QString& s)
{
    m_editor->setPlainText(s);
    m_editor->setFocus();
}

QString QueryWidget::textToRun() const
{
    const QString sel = m_editor->textCursor().selectedText();
    // Qt uses U+2029 as the paragraph separator in selectedText().
    if (!sel.isEmpty()) {
        QString s = sel;
        s.replace(QChar(0x2029), QChar('\n'));
        return s.trimmed();
    }
    return m_editor->toPlainText().trimmed();
}

void QueryWidget::appendLog(const QString& line)
{
    m_log->appendPlainText(QStringLiteral("[%1] %2")
                               .arg(QDateTime::currentDateTime().toString("HH:mm:ss"), line));
}

void QueryWidget::execute()
{
    if (m_running) {
        appendLog(tr("A query is already running."));
        return;
    }
    if (!m_db || !m_db->isOpen()) {
        appendLog(tr("Connection is not open."));
        return;
    }
    const QString sql = textToRun();
    if (sql.isEmpty())
        return;
    m_lastSql = sql; // store the user's original (with DELIMITERs etc.)
    runQuery(sql, /*addToHistory=*/true);
}

void QueryWidget::runQuery(const QString& userSql, bool addToHistory)
{
    if (m_running)
        return;
    if (!m_db || !m_db->isOpen()) {
        appendLog(tr("Connection is not open."));
        return;
    }
    // DELIMITER directives must be stripped, internal `;` in
    // BEGIN..END blocks preserved — splitStatements does both. Then we send
    // the first non-empty real statement; multi-statement isn't supported by
    // Qt's MySQL driver anyway.
    const QList<Stmt> stmts = splitStatements(userSql);
    if (stmts.isEmpty()) {
        appendLog(tr("Nothing to execute."));
        return;
    }
    const QString execSql = applyRowLimit(stmts.first().text, m_limitSpin->value());
    startQuery(execSql, userSql, addToHistory);
}

void QueryWidget::startQuery(const QString& execSql, const QString& userSql, bool addToHistory)
{
    appendLog(QStringLiteral("→ %1").arg(userSql.left(500)));

    m_running           = true;
    m_pendingAddHistory = addToHistory;
    m_pendingSql        = userSql; // history shows what the user typed
    m_runTimer.start();
    m_uiTickTimer->start();
    setRunningUi(true);

    QSqlDatabase* db  = m_db;
    QSqlQuery*    out = &m_workerQuery;

    auto work = [db, execSql, out]() -> QueryResult {
        QueryResult r;
        QElapsedTimer t;
        t.start();
        QSqlQuery q(*db);
        r.ok        = q.exec(execSql);
        r.elapsedMs = t.elapsed();
        if (!r.ok) {
            r.errorText = q.lastError().text();
            return r;
        }
        r.wasSelect = q.isSelect();
        if (r.wasSelect)
            *out = std::move(q);
        else
            r.affectedRows = q.numRowsAffected();
        return r;
    };

    m_watcher = new QFutureWatcher<QueryResult>(this);
    connect(m_watcher, &QFutureWatcher<QueryResult>::finished,
            this, &QueryWidget::onQueryFinished);
    m_watcher->setFuture(QtConcurrent::run(work));
}

void QueryWidget::onQueryFinished()
{
    QueryResult r;
    if (m_watcher)
        r = m_watcher->result();

    m_running = false;
    m_uiTickTimer->stop();
    setRunningUi(false);

    const QString sql           = m_pendingSql;
    const bool    addToHistory  = m_pendingAddHistory;
    m_pendingSql.clear();

    if (!r.ok) {
        m_model->setQuery(QSqlQuery(*m_db));
        appendLog(tr("✗ Error (%1 ms): %2").arg(r.elapsedMs).arg(r.errorText));
    } else if (r.wasSelect) {
        m_model->setQuery(std::move(m_workerQuery));
        while (m_model->canFetchMore())
            m_model->fetchMore();
        appendLog(tr("✓ Rows: %1, columns: %2 (%3 ms)")
                      .arg(m_model->rowCount()).arg(m_model->columnCount()).arg(r.elapsedMs));
        detectEditability();
        applyGridSettings();
    } else {
        m_model->setQuery(QSqlQuery(*m_db));
        appendLog(tr("✓ Affected rows: %1 (%2 ms)").arg(r.affectedRows).arg(r.elapsedMs));
    }

    if (addToHistory)
        Storage::instance().addHistory(m_connectionId, sql);

    if (m_watcher) {
        m_watcher->deleteLater();
        m_watcher = nullptr;
    }
}

void QueryWidget::cancel()
{
    if (!m_running || !m_owner)
        return;
    m_owner->killCurrentQuery();
    appendLog(tr("⏹ Cancel requested..."));
    m_runAct->setEnabled(false); // avoid double-clicks before worker returns
    m_runAct->setText(tr("Cancelling..."));
}

void QueryWidget::onUiTick()
{
    if (!m_running)
        return;
    m_runAct->setText(tr("Cancel (%1)").arg(formatDuration(m_runTimer.elapsed())));
}

void QueryWidget::setRunningUi(bool running)
{
    m_runAct->setEnabled(true);
    if (running)
        m_runAct->setText(tr("Cancel (%1)").arg(formatDuration(0)));
    else
        m_runAct->setText(tr("Run"));
}

QString QueryWidget::formatDuration(qint64 ms) const
{
    const qint64 s     = ms / 1000;
    const int    mins  = static_cast<int>(s / 60);
    const int    rest  = static_cast<int>(s % 60);
    const int    tenth = static_cast<int>((ms % 1000) / 100);
    return QStringLiteral("%1:%2.%3")
        .arg(mins)
        .arg(rest, 2, 10, QLatin1Char('0'))
        .arg(tenth);
}

void QueryWidget::detectEditability()
{
    m_editSchema.clear();
    m_editTable.clear();
    m_pkCols.clear();
    m_pkToCol.clear();

    if (!m_db || !m_db->isOpen())
        return;
    const QSqlRecord rec = m_model->record();
    if (rec.count() == 0)
        return;

    QString table;
    for (int i = 0; i < rec.count(); ++i) {
        const QString t = rec.field(i).tableName();
        if (t.isEmpty())
            return;
        if (table.isEmpty())
            table = t;
        else if (table.compare(t, Qt::CaseInsensitive) != 0)
            return;
    }

    QString schema;
    {
        QSqlQuery q(*m_db);
        if (q.exec(QStringLiteral("SELECT DATABASE()")) && q.next())
            schema = q.value(0).toString();
    }
    if (schema.isEmpty())
        return;

    QStringList pks;
    {
        QSqlQuery q(*m_db);
        q.prepare(QStringLiteral(
            "SELECT COLUMN_NAME FROM information_schema.KEY_COLUMN_USAGE "
            "WHERE TABLE_SCHEMA=? AND TABLE_NAME=? AND CONSTRAINT_NAME='PRIMARY' "
            "ORDER BY ORDINAL_POSITION"));
        q.addBindValue(schema);
        q.addBindValue(table);
        if (!q.exec())
            return;
        while (q.next())
            pks.append(q.value(0).toString());
    }
    if (pks.isEmpty())
        return;

    QHash<QString, int> mapping;
    for (const QString& pk : pks) {
        int found = -1;
        for (int i = 0; i < rec.count(); ++i) {
            if (rec.fieldName(i).compare(pk, Qt::CaseInsensitive) == 0) {
                found = i;
                break;
            }
        }
        if (found < 0)
            return;
        mapping.insert(pk, found);
    }

    m_editSchema = schema;
    m_editTable  = table;
    m_pkCols     = pks;
    m_pkToCol    = mapping;
}

QString QueryWidget::pkWhereForRow(int row) const
{
    QStringList parts;
    for (const QString& pk : m_pkCols) {
        const int      col = m_pkToCol.value(pk, -1);
        const QVariant v   = m_model->index(row, col).data();
        if (v.isNull())
            parts.append(QStringLiteral("`%1` IS NULL").arg(pk));
        else
            parts.append(QStringLiteral("`%1` = %2").arg(pk, sqlLiteral(v)));
    }
    return parts.join(QStringLiteral(" AND "));
}

void QueryWidget::onGridContextMenu(const QPoint& pos)
{
    const QModelIndex idx = m_grid->indexAt(pos);
    QMenu menu(this);

    QAction* actView     = menu.addAction(tr("View value..."));
    QAction* actViewHex  = menu.addAction(tr("View as hex..."));
    actView->setEnabled(idx.isValid());
    actViewHex->setEnabled(idx.isValid());
    menu.addSeparator();

    QAction* actCopyCell = menu.addAction(tr("Copy cell"));
    QAction* actCopyRow  = menu.addAction(tr("Copy row"));
    QAction* actCopyAll  = menu.addAction(tr("Copy table"));
    actCopyCell->setEnabled(idx.isValid());
    actCopyRow->setEnabled(idx.isValid());
    actCopyAll->setEnabled(m_model->rowCount() > 0);

    QAction* actEdit = nullptr;
    QAction* actNull = nullptr;
    QAction* actDel  = nullptr;
    if (!m_editTable.isEmpty() && idx.isValid()) {
        menu.addSeparator();
        actEdit = menu.addAction(tr("Edit value..."));
        actNull = menu.addAction(tr("Set to NULL"));
        actDel  = menu.addAction(tr("Delete row..."));
    }

    QAction* chosen = menu.exec(m_grid->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == actView)          showValueDialog(idx);
    else if (chosen == actViewHex)  showHexDialog(idx);
    else if (chosen == actCopyCell) copyCell(idx);
    else if (chosen == actCopyRow)  copyRow(idx.row());
    else if (chosen == actCopyAll)  copyAllRows();
    else if (chosen == actEdit)     editCellValue(idx);
    else if (chosen == actNull)     setCellNull(idx);
    else if (chosen == actDel)      deleteRowAt(idx.row());
}

void QueryWidget::showValueDialog(const QModelIndex& idx)
{
    if (!idx.isValid())
        return;
    const QString col  = m_model->headerData(idx.column(), Qt::Horizontal).toString();
    const QString text = gridText(m_model, idx.row(), idx.column());

    QDialog dlg(this);
    dlg.setWindowTitle(tr("View value — %1").arg(col));
    auto* edit = new QPlainTextEdit(&dlg);
    edit->setReadOnly(true);
    edit->setPlainText(text);
    edit->setFont(Settings::instance().queryEditorFont()); // monospace, hex aligns
    edit->setMinimumSize(640, 320);
    auto* btns = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(edit);
    lay->addWidget(btns);
    dlg.exec();
}

void QueryWidget::showHexDialog(const QModelIndex& idx)
{
    if (!idx.isValid())
        return;
    const QString  col = m_model->headerData(idx.column(), Qt::Horizontal).toString();
    const QVariant v   = idx.data(Qt::EditRole);

    QByteArray ba;
    if (v.isNull() || !v.isValid()) {
        // leave empty
    } else if (v.typeId() == QMetaType::QByteArray) {
        ba = v.toByteArray();
    } else {
        ba = v.toString().toUtf8();
    }

    // xxd-style dump: "00000000  1F 8B 08 00 ...  ........  |....abcd|"
    QString out;
    out.reserve(ba.size() * 4);
    for (int i = 0; i < ba.size(); i += 16) {
        QString hex;
        QString ascii;
        for (int j = 0; j < 16; ++j) {
            if (j == 8)
                hex += QLatin1Char(' ');
            if (i + j < ba.size()) {
                const unsigned char b = static_cast<unsigned char>(ba[i + j]);
                hex   += QStringLiteral("%1 ")
                             .arg(b, 2, 16, QLatin1Char('0'))
                             .toUpper();
                ascii += (b >= 0x20 && b < 0x7F) ? QChar(b) : QChar('.');
            } else {
                hex   += QStringLiteral("   ");
                ascii += QLatin1Char(' ');
            }
        }
        const QString offset = QStringLiteral("%1").arg(i, 8, 16, QLatin1Char('0')); // lowercase hex
        out += QStringLiteral("%1  %2 |%3|\n").arg(offset, hex, ascii);
    }
    if (ba.isEmpty())
        out = tr("(empty)");

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Hex view — %1 (%n byte(s))", "", ba.size()).arg(col));
    auto* edit = new QPlainTextEdit(&dlg);
    edit->setReadOnly(true);
    edit->setPlainText(out);
    edit->setFont(Settings::instance().queryEditorFont());
    edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit->setMinimumSize(760, 360);
    auto* btns = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(edit);
    lay->addWidget(btns);
    dlg.exec();
}

void QueryWidget::copyCell(const QModelIndex& idx)
{
    if (!idx.isValid())
        return;
    QApplication::clipboard()->setText(gridText(m_model, idx.row(), idx.column()));
}

void QueryWidget::copyRow(int row)
{
    if (row < 0 || row >= m_model->rowCount())
        return;
    QApplication::clipboard()->setText(rowAsTsv(m_model, row, m_model->columnCount()));
}

void QueryWidget::copyAllRows()
{
    const int rows = m_model->rowCount();
    const int cols = m_model->columnCount();
    if (rows == 0 || cols == 0)
        return;

    QStringList headers;
    headers.reserve(cols);
    for (int c = 0; c < cols; ++c)
        headers.append(m_model->headerData(c, Qt::Horizontal).toString());

    QStringList lines;
    lines.reserve(rows + 1);
    lines.append(headers.join(QLatin1Char('\t')));
    for (int r = 0; r < rows; ++r)
        lines.append(rowAsTsv(m_model, r, cols));

    QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
}

void QueryWidget::editCellValue(const QModelIndex& idx)
{
    if (m_editTable.isEmpty() || !idx.isValid())
        return;
    const QString col = m_model->headerData(idx.column(), Qt::Horizontal).toString();
    const QVariant cur = idx.data();

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edit value"));
    auto* lbl  = new QLabel(tr("New value for %1.%2:").arg(m_editTable, col), &dlg);
    auto* edit = new QPlainTextEdit(cur.toString(), &dlg);
    edit->setMinimumSize(420, 120);
    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(lbl);
    lay->addWidget(edit);
    lay->addWidget(btns);
    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString newVal = edit->toPlainText();
    const QString sql = QStringLiteral("UPDATE `%1`.`%2` SET `%3` = %4 WHERE %5;")
                            .arg(m_editSchema, m_editTable, col,
                                 sqlLiteral(newVal), pkWhereForRow(idx.row()));
    confirmAndExecuteWrite(sql);
}

void QueryWidget::setCellNull(const QModelIndex& idx)
{
    if (m_editTable.isEmpty() || !idx.isValid())
        return;
    const QString col = m_model->headerData(idx.column(), Qt::Horizontal).toString();
    const QString sql = QStringLiteral("UPDATE `%1`.`%2` SET `%3` = NULL WHERE %4;")
                            .arg(m_editSchema, m_editTable, col, pkWhereForRow(idx.row()));
    confirmAndExecuteWrite(sql);
}

void QueryWidget::deleteRowAt(int row)
{
    if (m_editTable.isEmpty() || row < 0 || row >= m_model->rowCount())
        return;
    const QString sql = QStringLiteral("DELETE FROM `%1`.`%2` WHERE %3;")
                            .arg(m_editSchema, m_editTable, pkWhereForRow(row));
    confirmAndExecuteWrite(sql);
}

void QueryWidget::confirmAndExecuteWrite(const QString& sql)
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Confirm SQL"));
    auto* lbl  = new QLabel(tr("The following statement will be executed:"), &dlg);
    auto* edit = new QPlainTextEdit(sql, &dlg);
    edit->setMinimumSize(640, 180);
    edit->setFont(Settings::instance().queryEditorFont());
    auto* btns = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
    auto* run  = btns->addButton(tr("Execute"), QDialogButtonBox::AcceptRole);
    run->setDefault(true);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(lbl);
    lay->addWidget(edit);
    lay->addWidget(btns);

    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString finalSql = edit->toPlainText().trimmed();
    if (finalSql.isEmpty())
        return;

    appendLog(QStringLiteral("→ %1").arg(finalSql.left(500)));
    QElapsedTimer t;
    t.start();
    QSqlQuery q(*m_db);
    const bool ok = q.exec(finalSql);
    const qint64 ms = t.elapsed();

    Storage::instance().addHistory(m_connectionId, finalSql);

    if (!ok) {
        appendLog(tr("✗ Error (%1 ms): %2").arg(ms).arg(q.lastError().text()));
        QMessageBox::warning(this, tr("SQL error"), q.lastError().text());
        return;
    }
    appendLog(tr("✓ Affected rows: %1 (%2 ms)").arg(q.numRowsAffected()).arg(ms));

    if (m_lastSql.isEmpty())
        return;
    const auto r = QMessageBox::question(this, tr("Refresh result"),
                                         tr("Re-run the original query to refresh the result?"),
                                         QMessageBox::Yes | QMessageBox::No,
                                         QMessageBox::Yes);
    if (r == QMessageBox::Yes)
        runQuery(m_lastSql, /*addToHistory=*/false);
}
