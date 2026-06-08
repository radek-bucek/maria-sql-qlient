// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Radek Bucek

#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

#include "MainWindow.h"
#include "Storage.h"

static QIcon buildAppIcon()
{
    QSvgRenderer renderer(QStringLiteral(":/icons/app-icon.svg"));
    QIcon icon;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        renderer.render(&p);
        icon.addPixmap(pm);
    }
    return icon;
}

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("maria-sql-qlient");
    QCoreApplication::setApplicationName("maria-sql-qlient");
    QApplication::setWindowIcon(buildAppIcon());

    app.setStyleSheet(QStringLiteral(R"(
        QListWidget, QTreeWidget, QTableView, QPlainTextEdit, QTextEdit {
            border: 1px solid #c0c0c0;
        }
        QSplitter::handle {
            background: transparent;
        }
    )"));

    Storage::instance().init();

    MainWindow w;
    w.resize(1400, 850);
    w.show();
    return app.exec();
}
