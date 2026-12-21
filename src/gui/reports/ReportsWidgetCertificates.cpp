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

#include "ReportsWidgetCertificates.h"

#include "core/CertificateVault.h"
#include "core/Config.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "gui/Clipboard.h"

#include <QBrush>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QMimeData>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QDir>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    constexpr int FingerprintRole = Qt::UserRole + 1;
    constexpr int UuidRole = Qt::UserRole + 2;
    constexpr int FingerprintHexRole = Qt::UserRole + 3;
} // namespace

ReportsWidgetCertificates::ReportsWidgetCertificates(QWidget* parent)
    : QWidget(parent)
    , m_tree(new QTreeWidget(this))
    , m_summary(new QLabel(this))
    , m_importButton(new QPushButton(tr("Import certificates…"), this))
    , m_copyButton(new QPushButton(tr("Copy SHA-256 fingerprint"), this))
    , m_copyHexButton(new QPushButton(tr("Copy SHA-256 (hex)"), this))
    , m_deleteButton(new QPushButton(tr("Delete certificate…"), this))
    , m_exportButton(new QPushButton(tr("Export…"), this))
    , m_editButton(new QPushButton(tr("Name and description…"), this))
{
    setAcceptDrops(true);
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("Certificates are stored as entries of this database, encrypted with it. "
                                "The file is an attachment of the entry; the password of a .p12/.pfx file is "
                                "kept in the entry's password field. Accepted: .pem .crt .cer .der .p7b .p12 .pfx."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_tree->setColumnCount(8);
    m_tree->setHeaderLabels({tr("Name"),
                             tr("Description"),
                             tr("Issuer"),
                             tr("SHA-256"),
                             tr("SHA-256 (hex)"),
                             tr("Expires"),
                             tr("Days left"),
                             tr("Key")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    layout->addWidget(m_summary);

    auto* bottom = new QHBoxLayout();
    bottom->addWidget(m_deleteButton);
    bottom->addStretch();
    bottom->addWidget(m_editButton);
    bottom->addWidget(m_copyButton);
    bottom->addWidget(m_copyHexButton);
    bottom->addWidget(m_exportButton);
    bottom->addWidget(m_importButton);
    layout->addLayout(bottom);

    connect(m_importButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::importCertificate);
    connect(m_copyButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::copyFingerprint);
    connect(m_copyHexButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::copyFingerprintHex);
    connect(m_deleteButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::deleteCertificate);
    connect(m_exportButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::exportCertificate);
    connect(m_editButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::editNameAndDescription);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this]() { editNameAndDescription(); });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ReportsWidgetCertificates::updateButtons);
    updateButtons();
}

void ReportsWidgetCertificates::loadSettings(QSharedPointer<Database> db)
{
    m_db = std::move(db);
    refresh();
}

void ReportsWidgetCertificates::saveSettings()
{
}

void ReportsWidgetCertificates::updateButtons()
{
    const bool selected = m_tree->currentItem() && m_tree->currentItem()->isSelected();
    m_copyButton->setEnabled(selected);
    m_copyHexButton->setEnabled(selected);
    m_deleteButton->setEnabled(selected && m_db);
    m_exportButton->setEnabled(selected && m_db);
    m_editButton->setEnabled(selected && m_db);
    m_importButton->setEnabled(static_cast<bool>(m_db));
}

Entry* ReportsWidgetCertificates::selectedEntry()
{
    auto* item = m_tree->currentItem();
    if (!m_db || !item || !m_db->rootGroup()) {
        return nullptr;
    }
    Entry* entry = m_db->rootGroup()->findEntryByUuid(item->data(0, UuidRole).toUuid());
    if (!entry || !CertificateVault::isVaultEntry(entry) || entry->isRecycled()) {
        refresh(); // the entry was changed or removed elsewhere
        return nullptr;
    }
    return entry;
}

void ReportsWidgetCertificates::editNameAndDescription()
{
    Entry* entry = selectedEntry();
    if (!entry) {
        return;
    }
    const QUuid uuid = entry->uuid();

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Name and description"));
    auto* form = new QFormLayout(&dialog);
    auto* nameEdit = new QLineEdit(entry->title(), &dialog);
    nameEdit->setPlaceholderText(CertificateVault::defaultName(entry));
    nameEdit->setToolTip(tr("Leave empty to use the name of the certificate."));
    auto* descriptionEdit = new QPlainTextEdit(entry->notes(), &dialog);
    descriptionEdit->setMinimumSize(420, 120);
    form->addRow(tr("Name:"), nameEdit);
    form->addRow(tr("Description:"), descriptionEdit);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    nameEdit->setFocus();
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    // the dialog ran a nested event loop: look the entry up again instead of reusing the pointer
    entry = (m_db && m_db->rootGroup()) ? m_db->rootGroup()->findEntryByUuid(uuid) : nullptr;
    if (!entry || !CertificateVault::setNameAndDescription(entry, nameEdit->text(), descriptionEdit->toPlainText())) {
        QMessageBox::warning(this, tr("Name and description"), tr("The database changed: try again."));
        refresh();
        return;
    }
    refresh();
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (m_tree->topLevelItem(i)->data(0, UuidRole).toUuid() == uuid) {
            m_tree->setCurrentItem(m_tree->topLevelItem(i));
            break;
        }
    }
}

void ReportsWidgetCertificates::exportCertificate()
{
    Entry* entry = selectedEntry();
    QString path;
    if (entry && exportEntry(this, entry, &path)) {
        m_summary->setToolTip(tr("Exported to %1").arg(QDir::toNativeSeparators(path)));
    }
}

bool ReportsWidgetCertificates::exportEntry(QWidget* parent, Entry* entry, QString* writtenPath)
{
    if (!entry || !CertificateVault::isVaultEntry(entry)) {
        return false;
    }
    // The dialogs below run nested event loops during which the database can be reloaded, locked or changed by
    // KeeShare: keep the identity (database + UUID), not the pointer, and look the entry up again after each one.
    const QUuid uuid = entry->uuid();
    const QPointer<Database> db = entry->database();
    const auto relookup = [&db, &uuid]() -> Entry* {
        Entry* e = (db && db->rootGroup()) ? db->rootGroup()->findEntryByUuid(uuid) : nullptr;
        return (e && CertificateVault::isVaultEntry(e) && !e->isRecycled()) ? e : nullptr;
    };

    const QString stored = CertificateVault::storedFileName(entry);
    const QString storedSuffix = QFileInfo(stored).suffix().toLower();
    const QString pemFilter = tr("Certificate only, PEM (*.pem *.crt)");
    const QString derFilter = tr("Certificate only, DER (*.cer *.der)");
    const QString originalFilter = tr("Original file, as imported (*.%1)").arg(storedSuffix.isEmpty() ? QStringLiteral("*") : storedSuffix);
    QStringList filters{pemFilter, derFilter};
    if (!stored.isEmpty()) {
        filters << originalFilter;
    }

    // a file name built from the title, without characters that file systems refuse
    QString base = entry->title().trimmed();
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    if (base.isEmpty()) {
        base = QStringLiteral("certificate");
    }

    QString selectedFilter = pemFilter;
    QString path = QFileDialog::getSaveFileName(
        parent, tr("Export certificate"), base + QStringLiteral(".pem"), filters.join(QStringLiteral(";;")), &selectedFilter);
    if (path.isEmpty()) {
        return false;
    }
    if (!(entry = relookup())) {
        QMessageBox::warning(parent, tr("Export certificate"), tr("The database changed: try again."));
        return false;
    }

    auto format = CertificateVault::ExportFormat::Pem;
    QString suffix = QStringLiteral("pem");
    if (selectedFilter == derFilter) {
        format = CertificateVault::ExportFormat::Der;
        suffix = QStringLiteral("cer");
    } else if (selectedFilter == originalFilter) {
        format = CertificateVault::ExportFormat::Original;
        suffix = storedSuffix;
    }
    if (QFileInfo(path).suffix().isEmpty() && !suffix.isEmpty()) {
        path += QLatin1Char('.') + suffix;
    }

    // Exporting the original file of a certificate with a private key writes the key outside the database
    if (format == CertificateVault::ExportFormat::Original && CertificateVault::storedFileHasPrivateKey(entry)) {
        const bool pkcs12 = entry->attributes()->value(CertificateVault::attribute("Format")) == QLatin1String("PKCS#12");
        QString text = tr("This file contains the <b>private key</b> of the certificate. Once exported, it is no longer "
                          "protected by the database.");
        text += QStringLiteral("<br><br>");
        text += pkcs12 ? tr("The key stays encrypted with the password of the .p12/.pfx file (the entry password).")
                       : tr("A PEM key may be stored <b>unencrypted</b>: anyone who reads the file can use the key.");
        QMessageBox box(QMessageBox::Warning, tr("Export certificate"), text, QMessageBox::Cancel, parent);
        box.setTextFormat(Qt::RichText);
        auto* exportButton = box.addButton(tr("Export with the private key"), QMessageBox::AcceptRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != exportButton) {
            return false;
        }
        if (!(entry = relookup())) {
            QMessageBox::warning(parent, tr("Export certificate"), tr("The database changed: try again."));
            return false;
        }
    }

    QString error;
    const QByteArray data = CertificateVault::exportData(entry, format, &error);
    if (data.isEmpty()) {
        QMessageBox::warning(parent, tr("Export certificate"), error);
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        QMessageBox::warning(parent, tr("Export certificate"), tr("Cannot write the file: %1").arg(file.errorString()));
        return false;
    }
    if (writtenPath) {
        *writtenPath = path;
    }
    return true;
}

void ReportsWidgetCertificates::deleteCertificate()
{
    auto* item = m_tree->currentItem();
    if (!m_db || !item || !m_db->rootGroup()) {
        return;
    }
    const QUuid uuid = item->data(0, UuidRole).toUuid();
    Entry* entry = m_db->rootGroup()->findEntryByUuid(uuid);
    if (!entry || !CertificateVault::isVaultEntry(entry)) {
        refresh(); // the entry was changed or removed elsewhere
        return;
    }

    const bool permanent = CertificateVault::deletesPermanently(m_db.data());
    QString text = tr("Delete the certificate \"%1\" (SHA-256 %2)?")
                       .arg(item->text(0).toHtmlEscaped(), item->data(0, FingerprintRole).toString());
    text += QStringLiteral("<br><br>");
    text += permanent ? tr("<b>This database has no recycle bin: the entry, its file and the stored password are "
                           "deleted for good. This cannot be undone.</b>")
                      : tr("The entry, with its file and stored password, is moved to the recycle bin.");
    QMessageBox box(permanent ? QMessageBox::Warning : QMessageBox::Question,
                    tr("Delete certificate"),
                    text,
                    QMessageBox::Cancel,
                    this);
    box.setTextFormat(Qt::RichText);
    auto* deleteButton = box.addButton(permanent ? tr("Delete permanently") : tr("Move to recycle bin"),
                                       QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != deleteButton) {
        return;
    }
    // the dialog ran a nested event loop: look the entry up again instead of reusing the pointer
    entry = (m_db && m_db->rootGroup()) ? m_db->rootGroup()->findEntryByUuid(uuid) : nullptr;
    if (!entry) {
        refresh();
        return;
    }

    CertificateVault::remove(m_db.data(), entry);
    refresh();
}

void ReportsWidgetCertificates::refresh()
{
    m_tree->clear();
    if (!m_db) {
        return;
    }

    const int alertDays = qMax(1, config()->get(Config::Security_CertificateAlertDays).toInt());
    const auto items = CertificateVault::items(m_db.data());
    int expired = 0;
    int soon = 0;
    for (const auto& item : items) {
        const qint64 days = item.info.daysLeft();
        auto* row = new QTreeWidgetItem(m_tree);
        row->setText(0, item.info.commonName);
        // the first line of the description in the list, the whole text in the tooltip
        const QString description = item.description.trimmed();
        const QString firstLine = description.section(QLatin1Char('\n'), 0, 0).trimmed();
        row->setText(1, description.contains(QLatin1Char('\n')) ? firstLine + QStringLiteral("…") : firstLine);
        row->setToolTip(1, description);
        row->setText(2, item.info.issuer);
        // Shortened for display (first and last bytes); the full value is in the tooltip and is what gets copied
        const QString& fp = item.info.sha256;
        row->setText(3, fp.size() > 35 ? fp.left(11) + QStringLiteral("…") + fp.right(11) : fp);
        row->setToolTip(3, fp);
        // the same fingerprint as one run of lowercase hexadecimal digits, shown whole
        row->setText(4, item.info.sha256Hex());
        row->setToolTip(4, item.info.sha256Hex());
        row->setText(5, QLocale().toString(item.info.notAfter.toLocalTime(), QLocale::ShortFormat));
        row->setText(6, item.info.isExpired() ? tr("Expired") : QString::number(days));
        row->setText(7, item.info.hasPrivateKey ? tr("Yes") : tr("No"));
        row->setData(0, FingerprintRole, item.info.sha256);
        row->setData(0, FingerprintHexRole, item.info.sha256Hex());
        row->setData(0, UuidRole, item.entry->uuid());
        row->setToolTip(0, item.info.subject);
        QBrush brush;
        if (item.info.isExpired()) {
            ++expired;
            brush = QBrush(QColor(0xc6, 0x28, 0x28));
        } else if (days <= alertDays) {
            ++soon;
            brush = QBrush(QColor(0xe0, 0x7b, 0x00));
        }
        if (brush.style() != Qt::NoBrush) {
            for (int c = 0; c < m_tree->columnCount(); ++c) {
                row->setForeground(c, brush);
            }
        }
    }

    if (items.isEmpty()) {
        m_summary->setText(tr("No certificate in this database. Use \"Import certificates…\" or drop files here."));
    } else {
        m_summary->setText(tr("%n certificate(s).", "", items.size()) + QLatin1Char(' ')
                           + tr("%1 expired, %2 expiring within %3 day(s).").arg(expired).arg(soon).arg(alertDays));
    }
    updateButtons();
}

void ReportsWidgetCertificates::copyFingerprint()
{
    auto* item = m_tree->currentItem();
    if (item) {
        // a fingerprint is public data: generic text, no secret handling
        Clipboard::instance()->setText(item->data(0, FingerprintRole).toString(), true, Clipboard::Kind::Text);
    }
}

void ReportsWidgetCertificates::copyFingerprintHex()
{
    auto* item = m_tree->currentItem();
    if (item) {
        // same public data, written without colons
        Clipboard::instance()->setText(item->data(0, FingerprintHexRole).toString(), true, Clipboard::Kind::Text);
    }
}

void ReportsWidgetCertificates::importCertificate()
{
    if (!m_db) {
        return;
    }
    const QStringList paths = QFileDialog::getOpenFileNames(
        this,
        tr("Import certificates"),
        QString(),
        tr("Certificates (*.pem *.crt *.cer *.cert *.der *.p7b *.p7c *.p12 *.pfx);;All files (*)"));
    importFiles(paths);
}

void ReportsWidgetCertificates::importFiles(const QStringList& paths)
{
    if (!m_db || paths.isEmpty()) {
        return;
    }

    int imported = 0;
    int duplicates = 0;
    QStringList failures;
    for (const auto& path : paths) {
        const QString name = QFileInfo(path).fileName();
        QFile f(path);
        QByteArray data;
        if (f.open(QIODevice::ReadOnly) && f.size() <= CertificateParser::MaxFileSize) {
            data = f.readAll();
        }
        if (data.isEmpty()) {
            failures << tr("%1: the file is empty, too large or cannot be read.").arg(name);
            continue;
        }

        QString password;
        if (CertificateParser::looksLikePkcs12(path, data)) {
            bool ok = false;
            password = QInputDialog::getText(this,
                                             tr("PKCS#12 password"),
                                             tr("Password of %1 (leave empty if none):").arg(name),
                                             QLineEdit::Password,
                                             QString(),
                                             &ok);
            if (!ok) {
                continue; // the user skips this file
            }
        }

        const auto result = CertificateVault::importBundle(m_db.data(), nullptr, path, data, password);
        password.fill(QLatin1Char('\0')); // best effort
        imported += result.imported;
        duplicates += result.duplicates;
        if (!result.error.isEmpty()) {
            failures << QStringLiteral("%1: %2").arg(name, result.error);
        }
    }

    refresh();

    QString message = tr("%n certificate(s) imported.", "", imported);
    if (duplicates > 0) {
        message += QLatin1Char(' ') + tr("%n already in the vault (skipped).", "", duplicates);
    }
    if (!failures.isEmpty()) {
        message += QStringLiteral("\n\n") + failures.join(QLatin1Char('\n'));
        QMessageBox::warning(this, tr("Import certificates"), message);
    } else if (paths.size() > 1 || imported == 0) {
        QMessageBox::information(this, tr("Import certificates"), message);
    }
    m_summary->setToolTip(message);
}

void ReportsWidgetCertificates::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_db && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void ReportsWidgetCertificates::dropEvent(QDropEvent* event)
{
    QStringList paths;
    for (const auto& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) {
            paths << url.toLocalFile();
        }
    }
    if (!paths.isEmpty()) {
        event->acceptProposedAction();
        importFiles(paths);
    }
}
