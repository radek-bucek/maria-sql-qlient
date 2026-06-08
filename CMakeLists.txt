cmake_minimum_required(VERSION 3.16)
project(maria-sql-qlient VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Svg Concurrent)

add_executable(maria-sql-qlient
    src/main.cpp
    src/MainWindow.cpp                src/MainWindow.h
    src/Storage.cpp                   src/Storage.h
    src/ConnectionInfo.h
    src/ConnectionsTab.cpp            src/ConnectionsTab.h
    src/ConnectionDialog.cpp          src/ConnectionDialog.h
    src/ConnectionTab.cpp             src/ConnectionTab.h
    src/SchemaTree.cpp                src/SchemaTree.h
    src/QueryWidget.cpp               src/QueryWidget.h
    src/HistoryWidget.cpp             src/HistoryWidget.h
    src/Settings.cpp                  src/Settings.h
    src/SettingsDialog.cpp            src/SettingsDialog.h
    resources/icons.qrc
)

target_link_libraries(maria-sql-qlient PRIVATE Qt6::Widgets Qt6::Sql Qt6::Svg Qt6::Concurrent)

include(GNUInstallDirs)

install(TARGETS maria-sql-qlient
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES packaging/maria-sql-qlient.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(FILES resources/app-icon.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME maria-sql-qlient.svg)

install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME})
