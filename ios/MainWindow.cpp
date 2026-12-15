/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 */

#include "MainWindow.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "keys/CompositeKey.h"
#include "keys/FileKey.h"
#include "keys/PasswordKey.h"
#include "keys/fido2/Fido2Keyring.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace
{
    constexpr int IdleLockMs = 5 * 60 * 1000; // lock after 5 minutes without touch
    constexpr int ClipboardClearMs = 30 * 1000; // copied secrets leave the clipboard after 30 seconds
    constexpr int ControlHeight = 52; // comfortable touch target

    QPushButton* bigButton(const QString& text, QWidget* parent)
    {
        auto* button = new QPushButton(text, parent);
        button->setMinimumHeight(ControlHeight);
        return button;
    }

    QString tr(const char* text)
    {
        return QCoreApplication::translate("MainWindow", text);
    }
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    m_pages = new QStackedWidget(this);
    m_pages->addWidget(buildUnlockPage());
    m_pages->addWidget(buildListPage());
    m_pages->addWidget(buildDetailPage());
    layout->addWidget(m_pages);

    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(IdleLockMs);
    connect(&m_idleTimer, &QTimer::timeout, this, &MainWindow::lock);

    m_clipboardTimer.setSingleShot(true);
    m_clipboardTimer.setInterval(ClipboardClearMs);
    connect(&m_clipboardTimer, &QTimer::timeout, this, &MainWindow::clearClipboardIfUnchanged);

    connect(qApp, &QGuiApplication::applicationStateChanged, this, &MainWindow::onApplicationStateChanged);
    qApp->installEventFilter(this);
}

MainWindow::~MainWindow()
{
    lock();
}

QWidget* MainWindow::buildUnlockPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setSpacing(14);

    auto* title = new QLabel(tr("KEEGO"), page);
    title->setStyleSheet(QStringLiteral("font-size: 30px; font-weight: bold;"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto* subtitle = new QLabel(tr("Read-only access to your KeePass database (kept in OneDrive or Files)."), page);
    subtitle->setWordWrap(true);
    subtitle->setAlignment(Qt::AlignCenter);
    layout->addWidget(subtitle);

    auto* chooseButton = bigButton(tr("Choose a database..."), page);
    connect(chooseButton, &QPushButton::clicked, this, &MainWindow::chooseDatabase);
    layout->addWidget(chooseButton);

    m_fileLabel = new QLabel(tr("No database selected."), page);
    m_fileLabel->setWordWrap(true);
    layout->addWidget(m_fileLabel);

    m_password = new QLineEdit(page);
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText(tr("Password (or recovery password)"));
    m_password->setMinimumHeight(ControlHeight);
    m_password->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    connect(m_password, &QLineEdit::returnPressed, this, &MainWindow::unlock);
    layout->addWidget(m_password);

    auto* showPassword = new QCheckBox(tr("Show password"), page);
    connect(showPassword, &QCheckBox::toggled, this, [this](bool on) {
        m_password->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    layout->addWidget(showPassword);

    auto* keyFileButton = bigButton(tr("Key file (optional)..."), page);
    connect(keyFileButton, &QPushButton::clicked, this, &MainWindow::chooseKeyFile);
    layout->addWidget(keyFileButton);
    m_keyFileLabel = new QLabel(page);
    m_keyFileLabel->setWordWrap(true);
    layout->addWidget(m_keyFileLabel);

    m_unlockButton = bigButton(tr("Unlock"), page);
    connect(m_unlockButton, &QPushButton::clicked, this, &MainWindow::unlock);
    layout->addWidget(m_unlockButton);

    m_status = new QLabel(page);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    layout->addStretch();
    return page;
}

QWidget* MainWindow::buildListPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* top = new QHBoxLayout();
    m_search = new QLineEdit(page);
    m_search->setPlaceholderText(tr("Search"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumHeight(ControlHeight);
    connect(m_search, &QLineEdit::textChanged, this, &MainWindow::refreshList);
    top->addWidget(m_search, 1);
    auto* lockButton = bigButton(tr("Lock"), page);
    connect(lockButton, &QPushButton::clicked, this, &MainWindow::lock);
    top->addWidget(lockButton);
    layout->addLayout(top);

    m_list = new QListWidget(page);
    m_list->setStyleSheet(QStringLiteral("QListWidget::item { padding: 14px; }"));
    connect(m_list, &QListWidget::itemClicked, this, &MainWindow::showEntry);
    layout->addWidget(m_list, 1);
    return page;
}

QWidget* MainWindow::buildDetailPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setSpacing(10);

    auto* back = bigButton(tr("Back"), page);
    connect(back, &QPushButton::clicked, this, [this] {
        m_detailPassword->clear();
        m_detailNotes->clear();
        m_currentEntry = QUuid();
        m_pages->setCurrentIndex(1);
    });
    layout->addWidget(back);

    m_detailTitle = new QLabel(page);
    m_detailTitle->setStyleSheet(QStringLiteral("font-size: 22px; font-weight: bold;"));
    m_detailTitle->setWordWrap(true);
    layout->addWidget(m_detailTitle);

    m_detailUser = new QLabel(page);
    m_detailUser->setWordWrap(true);
    m_detailUser->setTextInteractionFlags(Qt::NoTextInteraction);
    layout->addWidget(m_detailUser);
    auto* copyUser = bigButton(tr("Copy user name"), page);
    connect(copyUser, &QPushButton::clicked, this, [this] {
        if (auto* entry = m_db ? m_db->rootGroup()->findEntryByUuid(m_currentEntry) : nullptr) {
            copyField(entry->resolveMultiplePlaceholders(entry->username()), tr("User name"));
        }
    });
    layout->addWidget(copyUser);

    m_detailPassword = new QLineEdit(page);
    m_detailPassword->setReadOnly(true);
    m_detailPassword->setEchoMode(QLineEdit::Password);
    m_detailPassword->setMinimumHeight(ControlHeight);
    layout->addWidget(m_detailPassword);
    auto* row = new QHBoxLayout();
    auto* reveal = bigButton(tr("Show"), page);
    reveal->setCheckable(true);
    connect(reveal, &QPushButton::toggled, this, [this, reveal](bool on) {
        m_detailPassword->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        reveal->setText(on ? tr("Hide") : tr("Show"));
    });
    row->addWidget(reveal);
    auto* copyPassword = bigButton(tr("Copy password"), page);
    connect(copyPassword, &QPushButton::clicked, this, [this] {
        if (auto* entry = m_db ? m_db->rootGroup()->findEntryByUuid(m_currentEntry) : nullptr) {
            copyField(entry->resolveMultiplePlaceholders(entry->password()), tr("Password"));
        }
    });
    row->addWidget(copyPassword, 1);
    layout->addLayout(row);

    m_detailUrl = new QLabel(page);
    m_detailUrl->setWordWrap(true);
    layout->addWidget(m_detailUrl);

    m_detailTotp = new QLabel(page);
    layout->addWidget(m_detailTotp);
    m_copyTotp = bigButton(tr("Copy one-time code"), page);
    connect(m_copyTotp, &QPushButton::clicked, this, [this] {
        if (auto* entry = m_db ? m_db->rootGroup()->findEntryByUuid(m_currentEntry) : nullptr) {
            copyField(entry->totp(), tr("One-time code"));
        }
    });
    layout->addWidget(m_copyTotp);

    m_detailNotes = new QPlainTextEdit(page);
    m_detailNotes->setReadOnly(true);
    layout->addWidget(m_detailNotes, 1);
    return page;
}

void MainWindow::setStatus(const QString& text, bool error)
{
    m_status->setStyleSheet(error ? QStringLiteral("color: #c0392b;") : QStringLiteral("color: #1e8449;"));
    m_status->setText(text);
}

void MainWindow::chooseDatabase()
{
    // on iOS this opens the Files picker: OneDrive appears there when its app is installed
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a database"), QString(),
                                                      tr("KeePass databases (*.kdbx);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }
    removeImportedCopy();
    m_dbPath = path;
    m_fileLabel->setText(QFileInfo(path).fileName());
    setStatus(QString(), false);
}

void MainWindow::chooseKeyFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a key file"), QString(),
                                                      tr("All files (*)"));
    if (path.isEmpty()) {
        return;
    }
    m_keyFilePath = path;
    m_keyFileLabel->setText(QFileInfo(path).fileName());
}

void MainWindow::unlock()
{
    if (m_dbPath.isEmpty()) {
        setStatus(tr("Choose a database first."), true);
        return;
    }
    m_unlockButton->setEnabled(false);
    setStatus(tr("Unlocking..."), false);
    qApp->processEvents();

    QString error;
    auto db = QSharedPointer<Database>::create();

    // 1) public header only: tells whether a KEEGO FIDO2 security key is part of the key
    db->open(m_dbPath, nullptr, &error);
    Fido2KeyData fido;
    const bool fidoRequired = Fido2KeyData::read(db->publicCustomData(), fido, nullptr);

    auto key = QSharedPointer<CompositeKey>::create();
    const QString password = m_password->text();

    if (fidoRequired) {
        if (!(fido.keyOnly && fido.passwordWrap.isValid())) {
            m_unlockButton->setEnabled(true);
            setStatus(tr("This database needs a FIDO2 security key, which iOS cannot use. Only databases created "
                         "with a recovery password can be opened here."),
                      true);
            return;
        }
        if (password.isEmpty()) {
            m_unlockButton->setEnabled(true);
            setStatus(tr("Enter the recovery password of this database."), true);
            return;
        }
        // the recovery password unwraps the key component (Argon2: off the interface thread)
        const QByteArray passwordKey = PasswordKey(password).rawKey();
        const auto wrap = fido.passwordWrap;
        QByteArray component;
        auto future = QtConcurrent::run([&]() { return Fido2Keyring::unlockWithPassword(passwordKey, wrap, component); });
        while (!future.isFinished()) {
            qApp->processEvents(QEventLoop::AllEvents, 50);
        }
        if (!future.result()) {
            m_unlockButton->setEnabled(true);
            setStatus(tr("Incorrect recovery password."), true);
            return;
        }
        key->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        component.fill('\0');
    } else {
        if (!password.isEmpty()) {
            key->addKey(QSharedPointer<PasswordKey>::create(password));
        }
        if (!m_keyFilePath.isEmpty()) {
            auto fileKey = QSharedPointer<FileKey>::create();
            QString keyError;
            if (!fileKey->load(m_keyFilePath, &keyError)) {
                m_unlockButton->setEnabled(true);
                setStatus(tr("Key file: %1").arg(keyError), true);
                return;
            }
            key->addKey(fileKey);
        }
    }

    // 2) the real unlock (Argon2 / AES-KDF run here: off the interface thread)
    auto future = QtConcurrent::run([&]() {
        auto fresh = QSharedPointer<Database>::create();
        QString openError;
        const bool ok = fresh->open(m_dbPath, key, &openError);
        return std::make_tuple(ok, openError, fresh);
    });
    while (!future.isFinished()) {
        qApp->processEvents(QEventLoop::AllEvents, 50);
    }
    const auto [ok, openError, opened] = future.result();
    m_unlockButton->setEnabled(true);
    if (!ok) {
        setStatus(tr("Cannot unlock: %1").arg(openError), true);
        return;
    }

    m_db = opened;
    m_password->clear();
    setStatus(QString(), false);
    m_search->clear();
    refreshList();
    m_pages->setCurrentIndex(1);
    restartIdleTimer();
}

void MainWindow::refreshList()
{
    m_list->clear();
    if (!m_db || !m_db->rootGroup()) {
        return;
    }
    const QString filter = m_search->text().trimmed();
    QList<Entry*> entries = m_db->rootGroup()->entriesRecursive(false);
    std::sort(entries.begin(), entries.end(), [](const Entry* a, const Entry* b) {
        return a->title().compare(b->title(), Qt::CaseInsensitive) < 0;
    });
    for (Entry* entry : entries) {
        if (entry->isRecycled()) {
            continue;
        }
        const QString title = entry->title();
        const QString user = entry->username();
        if (!filter.isEmpty() && !title.contains(filter, Qt::CaseInsensitive)
            && !user.contains(filter, Qt::CaseInsensitive) && !entry->url().contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        auto* item = new QListWidgetItem(user.isEmpty() ? title : QStringLiteral("%1\n%2").arg(title, user), m_list);
        item->setData(Qt::UserRole, entry->uuid().toString());
    }
}

void MainWindow::showEntry(QListWidgetItem* item)
{
    if (!m_db || !item) {
        return;
    }
    const QUuid uuid = QUuid::fromString(item->data(Qt::UserRole).toString());
    Entry* entry = m_db->rootGroup()->findEntryByUuid(uuid);
    if (!entry) {
        return;
    }
    m_currentEntry = uuid;
    m_detailTitle->setText(entry->title());
    m_detailUser->setText(tr("User: %1").arg(entry->resolveMultiplePlaceholders(entry->username())));
    m_detailPassword->setText(entry->resolveMultiplePlaceholders(entry->password()));
    m_detailPassword->setEchoMode(QLineEdit::Password);
    m_detailUrl->setText(entry->url().isEmpty() ? QString() : tr("Address: %1").arg(entry->url()));
    const bool hasTotp = entry->hasTotp();
    m_copyTotp->setVisible(hasTotp);
    m_detailTotp->setVisible(hasTotp);
    if (hasTotp) {
        m_detailTotp->setText(tr("One-time code: %1").arg(entry->totp()));
    }
    m_detailNotes->setPlainText(entry->notes());
    m_pages->setCurrentIndex(2);
    restartIdleTimer();
}

void MainWindow::copyField(const QString& value, const QString& what)
{
    if (value.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(value);
    m_lastCopied = value;
    m_clipboardTimer.start();
    m_detailUrl->setText(tr("%1 copied. The clipboard is cleared in 30 seconds.").arg(what));
}

void MainWindow::clearClipboardIfUnchanged()
{
    auto* clipboard = QGuiApplication::clipboard();
    if (!m_lastCopied.isEmpty() && clipboard->text() == m_lastCopied) {
        clipboard->clear();
    }
    m_lastCopied.clear();
}

void MainWindow::lock()
{
    clearClipboardIfUnchanged();
    m_idleTimer.stop();
    if (m_detailPassword) {
        m_detailPassword->clear();
        m_detailNotes->clear();
        m_detailTitle->clear();
        m_detailUser->clear();
        m_detailUrl->clear();
        m_detailTotp->clear();
    }
    m_currentEntry = QUuid();
    if (m_list) {
        m_list->clear();
    }
    m_db.reset(); // the decrypted database leaves memory
    if (m_pages) {
        m_pages->setCurrentIndex(0);
    }
}

void MainWindow::removeImportedCopy()
{
    // the Files picker hands over a copy in the app's temporary folder: delete it once we are done with it
    if (!m_dbPath.isEmpty() && m_dbPath.contains(QStringLiteral("/tmp/"))) {
        QFile::remove(m_dbPath);
    }
}

void MainWindow::onApplicationStateChanged(Qt::ApplicationState state)
{
    // the app goes to the background (app switcher, home): lock at once
    if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended) {
        lock();
    }
}

void MainWindow::restartIdleTimer()
{
    if (m_db) {
        m_idleTimer.start();
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin
        || event->type() == QEvent::KeyPress) {
        restartIdleTimer();
    }
    return QWidget::eventFilter(watched, event);
}

#ifdef KEEGO_IOS_UI_TEST
void MainWindow::runTestStep(const QString& dbPath, const QString& password, const QString& step)
{
    m_dbPath = dbPath;
    m_fileLabel->setText(QFileInfo(dbPath).fileName());
    m_password->setText(password);
    unlock();
    qWarning().noquote() << "KEEGO_TEST window" << geometry() << "visible" << isVisible() << "db" << !m_db.isNull()
                         << "entries" << m_list->count() << "status" << m_status->text();
    if (!m_db) {
        return; // the status label shows why
    }
    if (step.startsWith(QLatin1String("search:"))) {
        m_search->setText(step.mid(7));
    }
    if (step.startsWith(QLatin1String("detail"))) {
        if (m_list->count() > 0) {
            showEntry(m_list->item(step.mid(6).toInt()));
        }
    }
    if (step == QLatin1String("lock")) {
        lock();
    }
}
#endif
