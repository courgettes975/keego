/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "ReportsWidgetSshKeys.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/Group.h"
#include "gui/Clipboard.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHostInfo>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    constexpr int IndexRole = Qt::UserRole + 1;

    // Small dialog: type, size, comment, expiry
    class GenerateDialog : public QDialog
    {
    public:
        explicit GenerateDialog(QWidget* parent)
            : QDialog(parent)
            , m_type(new QComboBox(this))
            , m_bits(new QComboBox(this))
            , m_comment(new QLineEdit(this))
            , m_expiry(new QSpinBox(this))
        {
            setWindowTitle(QObject::tr("Generate an SSH key"));
            auto* form = new QFormLayout(this);
            m_type->addItem(QStringLiteral("Ed25519"), static_cast<int>(SshKeyManager::KeyType::Ed25519));
            m_type->addItem(QStringLiteral("RSA"), static_cast<int>(SshKeyManager::KeyType::Rsa));
            m_type->addItem(QStringLiteral("ECDSA"), static_cast<int>(SshKeyManager::KeyType::Ecdsa));
            form->addRow(QObject::tr("Type"), m_type);
            form->addRow(QObject::tr("Size (bits)"), m_bits);
            const QString user = QProcessEnvironment::systemEnvironment().value(QStringLiteral("USERNAME"),
                                                                                QStringLiteral("user"));
            m_comment->setText(user + QLatin1Char('@') + QHostInfo::localHostName());
            form->addRow(QObject::tr("Comment"), m_comment);
            m_expiry->setRange(0, 3650);
            m_expiry->setValue(365);
            m_expiry->setSpecialValueText(QObject::tr("Never"));
            m_expiry->setSuffix(QObject::tr(" days"));
            form->addRow(QObject::tr("Expires after"), m_expiry);
            auto* note = new QLabel(QObject::tr("The private key is stored in the database, not protected by a "
                                                "passphrase of its own."),
                                    this);
            note->setWordWrap(true);
            form->addRow(note);
            auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
            form->addRow(buttons);
            connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
            connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
            connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { updateBits(); });
            updateBits();
        }

        SshKeyManager::KeyType type() const
        {
            return static_cast<SshKeyManager::KeyType>(m_type->currentData().toInt());
        }
        int bits() const
        {
            return m_bits->currentData().toInt();
        }
        QString comment() const
        {
            return m_comment->text().trimmed();
        }
        int expiryDays() const
        {
            return m_expiry->value();
        }

    private:
        void updateBits()
        {
            m_bits->clear();
            const auto t = type();
            const auto sizes = SshKeyManager::bitSizes(t);
            if (sizes.isEmpty()) {
                m_bits->addItem(QStringLiteral("256"), 256);
                m_bits->setEnabled(false);
                return;
            }
            m_bits->setEnabled(true);
            for (int s : sizes) {
                m_bits->addItem(QString::number(s), s);
            }
            m_bits->setCurrentIndex(m_bits->findData(SshKeyManager::defaultBits(t)));
        }

        QComboBox* m_type;
        QComboBox* m_bits;
        QLineEdit* m_comment;
        QSpinBox* m_expiry;
    };

    // Exported keys are readable by the owner only (0600), like attachments saved by KeePassXC: the permissions
    // are set right after opening, before any byte is written, also when an existing file is overwritten.
    bool writeFile(const QString& path, const QByteArray& data)
    {
        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
               && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(data) == data.size();
    }
} // namespace

ReportsWidgetSshKeys::ReportsWidgetSshKeys(QWidget* parent)
    : QWidget(parent)
    , m_tree(new QTreeWidget(this))
    , m_summary(new QLabel(this))
    , m_generateButton(new QPushButton(tr("Generate…"), this))
    , m_importButton(new QPushButton(tr("Import…"), this))
    , m_copyPublicButton(new QPushButton(tr("Copy public key"), this))
    , m_copyFingerprintButton(new QPushButton(tr("Copy fingerprint"), this))
    , m_savePublicButton(new QPushButton(tr("Save public key…"), this))
    , m_exportPrivateButton(new QPushButton(tr("Export private key…"), this))
{
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("SSH keys are stored as entries of this database (the private key is an "
                                "attachment). Keys created here work with the SSH agent settings of the entry."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_tree->setColumnCount(6);
    m_tree->setHeaderLabels({tr("Name"), tr("Type"), tr("Fingerprint"), tr("Comment"), tr("Expires"), tr("Agent")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);
    layout->addWidget(m_summary);

    auto* row1 = new QHBoxLayout();
    row1->addWidget(m_generateButton);
    row1->addWidget(m_importButton);
    row1->addStretch();
    row1->addWidget(m_copyPublicButton);
    row1->addWidget(m_copyFingerprintButton);
    layout->addLayout(row1);
    auto* row2 = new QHBoxLayout();
    row2->addStretch();
    row2->addWidget(m_savePublicButton);
    row2->addWidget(m_exportPrivateButton);
    layout->addLayout(row2);

    connect(m_generateButton, &QPushButton::clicked, this, &ReportsWidgetSshKeys::generateKey);
    connect(m_importButton, &QPushButton::clicked, this, &ReportsWidgetSshKeys::importKey);
    connect(m_copyPublicButton, &QPushButton::clicked, this, &ReportsWidgetSshKeys::copyPublicKey);
    connect(m_copyFingerprintButton, &QPushButton::clicked, this, &ReportsWidgetSshKeys::copyFingerprint);
    connect(m_savePublicButton, &QPushButton::clicked, this, &ReportsWidgetSshKeys::savePublicKey);
    connect(m_exportPrivateButton, &QPushButton::clicked, this, &ReportsWidgetSshKeys::exportPrivateKey);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ReportsWidgetSshKeys::updateButtons);
    updateButtons();
}

void ReportsWidgetSshKeys::loadSettings(QSharedPointer<Database> db)
{
    m_db = std::move(db);
    refresh();
}

void ReportsWidgetSshKeys::saveSettings()
{
}

bool ReportsWidgetSshKeys::currentKey(SshKeyManager::KeyInfo& out) const
{
    auto* item = m_tree->currentItem();
    if (!item || !item->isSelected()) {
        return false;
    }
    const int index = item->data(0, IndexRole).toInt();
    if (index < 0 || index >= m_keys.size()) {
        return false;
    }
    // the cached Entry* may be stale: look the entry up again in the live tree (an old, released database has an
    // empty root group, so the lookup fails instead of touching freed memory)
    Entry* entry = (m_db && m_db->rootGroup() && index < m_keyUuids.size())
                       ? m_db->rootGroup()->findEntryByUuid(m_keyUuids[index])
                       : nullptr;
    if (!entry) {
        return false;
    }
    out = m_keys[index];
    out.entry = entry;
    return true;
}

void ReportsWidgetSshKeys::updateButtons()
{
    SshKeyManager::KeyInfo key;
    const bool has = currentKey(key);
    m_copyPublicButton->setEnabled(has && !key.publicKey.isEmpty());
    m_copyFingerprintButton->setEnabled(has && !key.sha256.isEmpty());
    m_savePublicButton->setEnabled(has && !key.publicKey.isEmpty());
    m_exportPrivateButton->setEnabled(has && key.entry && key.entry->attachments()->hasKey(key.attachmentName));
    m_generateButton->setEnabled(static_cast<bool>(m_db));
    m_importButton->setEnabled(static_cast<bool>(m_db));
}

void ReportsWidgetSshKeys::refresh()
{
    m_tree->clear();
    m_keys.clear();
    m_keyUuids.clear();
    if (!m_db) {
        updateButtons();
        return;
    }

    m_keys = SshKeyManager::list(m_db.data());
    for (const auto& k : m_keys) {
        m_keyUuids.append(k.entry->uuid());
    }
    int expired = 0;
    for (int i = 0; i < m_keys.size(); ++i) {
        const auto& k = m_keys[i];
        auto* row = new QTreeWidgetItem(m_tree);
        row->setText(0, k.entry->title());
        row->setText(1, k.infoAvailable ? k.type : (k.encrypted ? tr("encrypted") : tr("unknown")));
        row->setText(2, k.infoAvailable ? k.sha256 : QString());
        row->setText(3, k.comment);
        const auto& ti = k.entry->timeInfo();
        if (ti.expires()) {
            row->setText(4, QLocale().toString(ti.expiryTime().toLocalTime(), QLocale::ShortFormat));
            if (k.entry->isExpired()) {
                ++expired;
                for (int c = 0; c < m_tree->columnCount(); ++c) {
                    row->setForeground(c, QBrush(QColor(0xc6, 0x28, 0x28)));
                }
            }
        } else {
            row->setText(4, tr("Never"));
        }
        row->setText(5, k.agentConfigured ? tr("Configured") : tr("No"));
        row->setData(0, IndexRole, i);
        if (!k.infoAvailable) {
            row->setToolTip(2, tr("The public part cannot be read without the passphrase."));
        }
    }

    m_summary->setText(m_keys.isEmpty() ? tr("No SSH key in this database.")
                                        : tr("%n SSH key(s).", "", m_keys.size()) + QLatin1Char(' ')
                                              + tr("%1 expired.").arg(expired));
    updateButtons();
}

void ReportsWidgetSshKeys::generateKey()
{
    if (!m_db) {
        return;
    }
    GenerateDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    setEnabled(false); // RSA generation can take a moment
    QString error;
    auto* entry = SshKeyManager::generate(
        m_db.data(), nullptr, dialog.type(), dialog.bits(), dialog.comment(), dialog.expiryDays(), &error);
    setEnabled(true);
    if (!entry) {
        QMessageBox::warning(this, tr("Generate an SSH key"), error);
        return;
    }
    refresh();
}

void ReportsWidgetSshKeys::importKey()
{
    if (!m_db) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tr("Import an SSH private key"));
    if (path.isEmpty()) {
        return;
    }
    QFile f(path);
    QByteArray data;
    if (f.open(QIODevice::ReadOnly) && f.size() <= SshKeyManager::MaxKeyFileSize) {
        data = f.readAll();
    }
    QString error;
    auto* entry = SshKeyManager::importKey(m_db.data(), nullptr, path, data, QString(), 0, &error);
    if (!entry) {
        QMessageBox::warning(this, tr("Import an SSH private key"), error);
        return;
    }
    refresh();
}

void ReportsWidgetSshKeys::copyPublicKey()
{
    SshKeyManager::KeyInfo key;
    if (currentKey(key)) {
        // a public key is not secret: generic text
        Clipboard::instance()->setText(key.publicKey, true, Clipboard::Kind::Text);
    }
}

void ReportsWidgetSshKeys::copyFingerprint()
{
    SshKeyManager::KeyInfo key;
    if (currentKey(key)) {
        Clipboard::instance()->setText(key.sha256, true, Clipboard::Kind::Text);
    }
}

void ReportsWidgetSshKeys::savePublicKey()
{
    SshKeyManager::KeyInfo key;
    if (!currentKey(key)) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Save public key"), key.attachmentName + ".pub");
    if (!path.isEmpty() && !writeFile(path, SshKeyManager::publicKeyFile(key))) {
        QMessageBox::warning(this, tr("Save public key"), tr("Cannot write the file."));
    }
}

void ReportsWidgetSshKeys::exportPrivateKey()
{
    SshKeyManager::KeyInfo key;
    if (!currentKey(key) || !key.entry->attachments()->hasKey(key.attachmentName)) {
        return;
    }
    const auto answer = QMessageBox::warning(
        this,
        tr("Export private key"),
        tr("The private key will be written to a file WITHOUT encryption. Anyone who can read that file can use "
           "the key. Continue?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Export private key"), key.attachmentName);
    // the dialogs ran nested event loops: resolve the entry again before reading it
    if (path.isEmpty() || !currentKey(key) || !key.entry->attachments()->hasKey(key.attachmentName)) {
        return;
    }
    if (!writeFile(path, key.entry->attachments()->value(key.attachmentName))) {
        QMessageBox::warning(this, tr("Export private key"), tr("Cannot write the file."));
    }
}
