/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 */

#ifndef KEEGO_IOS_MAINWINDOW_H
#define KEEGO_IOS_MAINWINDOW_H

#include <QList>
#include <QPointer>
#include <QSharedPointer>
#include <QTimer>
#include <QUuid>
#include <QWidget>

class Database;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

/**
 * KEEGO for iOS: read-only viewer for a KDBX database (opened from the Files app, so from OneDrive too).
 * The database is never written back and the key never leaves memory.
 */
class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

#ifdef KEEGO_IOS_UI_TEST
    // Test builds only (CMake option KEEGO_IOS_UI_TEST, OFF by default): scripted unlock from the command line
    void runTestStep(const QString& dbPath, const QString& password, const QString& step);
#endif

private slots:
    void chooseDatabase();
    void chooseKeyFile();
    void unlock();
    void lock();
    void refreshList();
    void showEntry(QListWidgetItem* item);
    void copyField(const QString& value, const QString& what);
    void clearClipboardIfUnchanged();
    void onApplicationStateChanged(Qt::ApplicationState state);

private:
    QWidget* buildUnlockPage();
    QWidget* buildListPage();
    QWidget* buildDetailPage();
    void setStatus(const QString& text, bool error);
    void restartIdleTimer();
    bool eventFilter(QObject* watched, QEvent* event) override;
    void removeImportedCopy();

    QStackedWidget* m_pages = nullptr;

    // unlock page
    QLabel* m_fileLabel = nullptr;
    QLineEdit* m_password = nullptr;
    QLabel* m_keyFileLabel = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_unlockButton = nullptr;

    // list page
    QLineEdit* m_search = nullptr;
    QListWidget* m_list = nullptr;

    // detail page
    QLabel* m_detailTitle = nullptr;
    QLabel* m_detailUser = nullptr;
    QLineEdit* m_detailPassword = nullptr;
    QLabel* m_detailUrl = nullptr;
    QLabel* m_detailTotp = nullptr;
    QPlainTextEdit* m_detailNotes = nullptr;
    QPushButton* m_copyTotp = nullptr;
    QUuid m_currentEntry;

    QString m_dbPath;
    QString m_keyFilePath;
    QSharedPointer<Database> m_db;
    QTimer m_idleTimer;
    QTimer m_clipboardTimer;
    QString m_lastCopied;
};

#endif // KEEGO_IOS_MAINWINDOW_H
