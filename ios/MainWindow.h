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
class Entry;
class Group;
class QAbstractButton;
class QComboBox;
class QPlainTextEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QScrollArea;
class QSlider;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

/**
 * KEEGO for iOS: read-only viewer for a KDBX database (opened from the Files app, so from OneDrive too).
 * Changes are saved on this device only; sending them back to the cloud is a separate step the user confirms.
 * The key never leaves memory.
 *
 * Look and feel follow the iOS conventions (grouped lists, navigation bar with a back button, cards, tap a field
 * to copy it, light and dark appearance).
 */
class MainWindow : public QWidget
{
    Q_OBJECT

public:
    static QString pendingDir();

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
    void openItem(QListWidgetItem* item);
    void goBack();
    void copyField(const QString& value, const QString& what);
    void clearClipboardIfUnchanged();
    void updateTotp();
    void regeneratePassword();
    void selectTab(int tab);
    void onPageChanged(int index);
    void onApplicationStateChanged(Qt::ApplicationState state);

private:
    enum Page
    {
        PageUnlock = 0,
        PageVault,
        PageDetail,
        PageCodes,
        PageGenerator,
        PageSettings,
        PageEditor
    };

    QWidget* buildEditorPage();
    void openEditor(const QUuid& entryUuid);
    void leaveEditor();
    void saveEditor();
    void trashEntry();
    bool persistChanges(QString* error);
    bool verifySavedCopy(QString* error);
    void sendToCloud();
    void discardLocalChanges();
    void restorePending();
    void updateDirtyUi();
    void positionAddButton();
    QString biometricId() const;
    void unlockWithBiometrics();
    void updateBiometricUi();
    void publishForAutofill();
    void publishForWatch();
    QByteArray watchPayload() const;
    void updateWatchUi();
    void scanOtp(bool newEntry);
    void handleScannedOtp(const QString& text, bool newEntry);
    void scanProblem(const QString& text, bool newEntry);
    void offerBiometrics(const QString& password);
    void setBiometricEnabled(bool on);
    QWidget* buildCodesPage();
    QWidget* buildGeneratorPage();
    QWidget* buildSettingsPage();
    void refreshCodes();
    void updateCodeItems();
    void refreshSettings();
    QWidget* buildUnlockPage();
    QWidget* buildBrowsePage();
    QWidget* buildDetailPage();
    void setStatus(const QString& text, bool error);
    void showToast(const QString& text);
    void showEntryDetail(Entry* entry);
    void clearDetail();
    Group* currentGroup() const;
    void restartIdleTimer();
    // lock(), but the clipboard can be left alone (the app going to the background must not empty it)
    void lockNow(bool clearClipboard);
    void applyPreferences();
    void openTrash();
    void openHistory();
    void openHealth();
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void removeImportedCopy();

    QStackedWidget* m_pages = nullptr;

    // unlock page
    QLabel* m_fileLabel = nullptr;
    QLineEdit* m_password = nullptr;
    QLabel* m_keyFileLabel = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_unlockButton = nullptr;

    // browse page
    QLabel* m_browseTitle = nullptr;
    QPushButton* m_backButton = nullptr;
    QLineEdit* m_search = nullptr;
    QListWidget* m_list = nullptr;
    QUuid m_currentGroup;

    // detail page
    QPushButton* m_detailBack = nullptr;
    QWidget* m_detailContent = nullptr;
    QVBoxLayout* m_detailLayout = nullptr;
    QLabel* m_totpCode = nullptr;
    QLabel* m_totpRemaining = nullptr;
    QUuid m_currentEntry;

    // tab bar and the other main pages
    QWidget* m_tabBar = nullptr;
    QList<QToolButton*> m_tabButtons;
    QListWidget* m_codesList = nullptr;
    QLabel* m_codesEmpty = nullptr;
    QLabel* m_genOutput = nullptr;
    QLabel* m_genStrength = nullptr;
    QLabel* m_genLengthLabel = nullptr;
    QSlider* m_genLength = nullptr;
    QAbstractButton* m_genUpper = nullptr;
    QAbstractButton* m_genLower = nullptr;
    QAbstractButton* m_genDigits = nullptr;
    QAbstractButton* m_genSymbols = nullptr;
    QAbstractButton* m_genAmbiguous = nullptr;
    QString m_generated;
    QVBoxLayout* m_settingsLayout = nullptr;
    QLabel* m_settingsDb = nullptr;
    QLabel* m_settingsCount = nullptr;

    // entry editor
    QLabel* m_edHeading = nullptr;
    QLabel* m_edError = nullptr;
    QLineEdit* m_edTitle = nullptr;
    QLineEdit* m_edUser = nullptr;
    QLineEdit* m_edPassword = nullptr;
    QLineEdit* m_edUrl = nullptr;
    QLineEdit* m_edTags = nullptr;
    QLabel* m_trashValue = nullptr;
    QLineEdit* m_edTotp = nullptr;
    QPlainTextEdit* m_edNotes = nullptr;
    QComboBox* m_edGroup = nullptr;
    QPushButton* m_edDelete = nullptr;
    QUuid m_editingEntry;
    QPushButton* m_detailEdit = nullptr;
    QPushButton* m_addButton = nullptr;
    QPushButton* m_banner = nullptr;
    QPushButton* m_sendButton = nullptr;
    QPushButton* m_discardButton = nullptr;
    QPushButton* m_faceIdButton = nullptr; // unlock page
    QWidget* m_faceIdCard = nullptr; // settings page
    QAbstractButton* m_faceIdSwitch = nullptr;
    QAbstractButton* m_iconsSwitch = nullptr;
    QWidget* m_autofillCard = nullptr;
    QWidget* m_watchCard = nullptr;
    QAbstractButton* m_watchSwitch = nullptr;
    QLabel* m_watchStatus = nullptr;
    QAbstractButton* m_autofillSwitch = nullptr;
    bool m_unlockViaBiometrics = false;
    bool m_dirty = false; // changes saved on this device and not sent to the cloud yet
    QString m_displayName; // file name of the database as chosen in Files

    QLabel* m_toast = nullptr;
    QTimer m_toastTimer;
    QTimer m_totpTimer;

    QString m_dbPath;
    QString m_keyFilePath;
    QSharedPointer<Database> m_db;
    QTimer m_idleTimer;
    QTimer m_clipboardTimer;
    QString m_lastCopied;
};

#endif // KEEGO_IOS_MAINWINDOW_H
