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

#include "ReportsWidgetPki.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "gui/Clipboard.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace
{
    constexpr int RowRole = Qt::UserRole;

    QString dateText(const QDateTime& dt)
    {
        return dt.toUTC().toString(QStringLiteral("yyyy-MM-dd"));
    }

    QString stateText(const CertificateInfo& info)
    {
        const qint64 days = info.daysLeft();
        if (days < 0) {
            return QCoreApplication::translate("ReportsWidgetPki", "Expired");
        }
        return QCoreApplication::translate("ReportsWidgetPki", "%n day(s) left", "", static_cast<int>(days));
    }
} // namespace

ReportsWidgetPki::ReportsWidgetPki(QWidget* parent)
    : QWidget(parent)
    , m_module(new QComboBox(this))
    , m_browseButton(new QPushButton(tr("Browse…"), this))
    , m_pivButton(new QPushButton(tr("Read PIV cards"), this))
    , m_moduleButton(new QPushButton(tr("Read the PKCS#11 module"), this))
    , m_tree(new QTreeWidget(this))
    , m_details(new QTextBrowser(this))
    , m_associated(new QTreeWidget(this))
    , m_status(new QLabel(this))
    , m_associateButton(new QPushButton(tr("Associate with an entry…"), this))
    , m_exportButton(new QPushButton(tr("Save the certificate (.cer)…"), this))
    , m_copyButton(new QPushButton(tr("Copy the diagnostic"), this))
{
    // The page scrolls instead of squeezing its lists when the window is small
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto* layout = new QVBoxLayout(content);

    auto* intro = new QLabel(tr("Public certificates of your smart cards and security keys. KEEGO never asks for or "
                                "sends a PIN, never uses a private key and never signs anything: only public data "
                                "is read. Objects protected by the PIN are therefore not listed."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // sources
    auto* pivRow = new QHBoxLayout();
    pivRow->addWidget(m_pivButton);
    pivRow->addStretch();
    layout->addLayout(pivRow);
    auto* sources = new QHBoxLayout();
    sources->addWidget(new QLabel(tr("PKCS#11 module:"), this));
    m_module->setEditable(true);
    m_module->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_module->lineEdit()->setPlaceholderText(tr("Path of a PKCS#11 module (.dll) of your token"));
    m_module->addItems(HardwarePki::candidateModules());
    if (m_module->count() == 0) {
        m_module->setCurrentIndex(-1);
    }
    sources->addWidget(m_module, 1);
    sources->addWidget(m_browseButton);
    sources->addWidget(m_moduleButton);
    layout->addLayout(sources);

    // inventory
    m_tree->setHeaderLabels({tr("Token / certificate"), tr("Issuer"), tr("Expires"), tr("State")});
    m_tree->setRootIsDecorated(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_tree->setMinimumHeight(170);
    layout->addWidget(m_tree, 3);

    m_details->setOpenLinks(false);
    m_details->setMinimumHeight(140);
    layout->addWidget(m_details, 2);

    auto* associatedTitle = new QLabel(tr("Certificates already associated with entries of this database"), this);
    layout->addWidget(associatedTitle);
    m_associated->setHeaderLabels({tr("Entry"), tr("Token"), tr("Expires"), tr("State")});
    m_associated->setRootIsDecorated(false);
    m_associated->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_associated->setMinimumHeight(80);
    m_associated->setMaximumHeight(120);
    layout->addWidget(m_associated, 1);

    m_status->setWordWrap(true);
    // device-supplied strings (certificate CN, token labels, logs) reach this label: never interpret them as HTML
    m_status->setTextFormat(Qt::PlainText);
    layout->addWidget(m_status);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch();
    buttons->addWidget(m_copyButton);
    buttons->addWidget(m_exportButton);
    buttons->addWidget(m_associateButton);
    layout->addLayout(buttons);

    connect(m_pivButton, &QPushButton::clicked, this, &ReportsWidgetPki::scan);
    connect(m_browseButton, &QPushButton::clicked, this, &ReportsWidgetPki::browseModule);
    connect(m_moduleButton, &QPushButton::clicked, this, &ReportsWidgetPki::scanSelectedModule);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ReportsWidgetPki::selectionChanged);
    connect(m_associateButton, &QPushButton::clicked, this, &ReportsWidgetPki::associateSelected);
    connect(m_exportButton, &QPushButton::clicked, this, &ReportsWidgetPki::exportSelected);
    connect(m_copyButton, &QPushButton::clicked, this, &ReportsWidgetPki::copyReport);

    m_associateButton->setEnabled(false);
    m_exportButton->setEnabled(false);
    m_copyButton->setEnabled(false);
    m_details->setPlainText(tr("Click \"Read PIV cards\", or choose the PKCS#11 module of your token and click "
                               "\"Read the PKCS#11 module\"."));
}

void ReportsWidgetPki::loadSettings(QSharedPointer<Database> db)
{
    m_db = db;
    refreshAssociations();
    selectionChanged();
}

void ReportsWidgetPki::saveSettings()
{
}

QString ReportsWidgetPki::reportText() const
{
    return m_text;
}

void ReportsWidgetPki::scan()
{
    setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();

    m_piv = HardwarePki::scanPiv();
    m_pivScanned = true;
    rebuildTree();

    QApplication::restoreOverrideCursor();
    setEnabled(true);
}

void ReportsWidgetPki::browseModule()
{
    const QString start = m_module->currentText().isEmpty() ? QString() : QFileInfo(m_module->currentText()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("PKCS#11 module"), start, tr("Libraries (*.dll);;All files (*)"));
    if (!path.isEmpty()) {
        m_module->setCurrentText(QDir::toNativeSeparators(path));
    }
}

void ReportsWidgetPki::scanSelectedModule()
{
    const QString path = m_module->currentText().trimmed();
    if (path.isEmpty()) {
        m_status->setText(tr("Choose a PKCS#11 module first."));
        return;
    }
    scanModule(path, true);
}

bool ReportsWidgetPki::scanModule(const QString& path, bool askConsent)
{
    if (askConsent) {
        const QString state = HardwarePki::signatureState(path);
        const auto answer = QMessageBox::warning(
            this,
            tr("Load a PKCS#11 module"),
            tr("Reading a PKCS#11 module runs the code of this file inside KEEGO.\n\n"
               "Only load a module that comes from the maker of your token or from a project you trust (for "
               "example OpenSC).\n\n"
               "File: %1\nSignature: %2\n\n"
               "KEEGO only reads public certificates: it never asks for a PIN and never uses a private key. "
               "Load this module?")
                .arg(QDir::toNativeSeparators(path), HardwarePki::signatureText(state)),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return false;
        }
    }

    setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();

    m_pkcs11 = HardwarePki::scanPkcs11(path);
    m_moduleScanned = true;
    rebuildTree();

    QApplication::restoreOverrideCursor();
    setEnabled(true);
    return true;
}

void ReportsWidgetPki::rebuildTree()
{
    m_tree->clear();
    m_rows.clear();

    auto addTokens = [this](const QList<HardwarePki::Token>& tokens) {
        for (const auto& token : tokens) {
            auto* tokenItem = new QTreeWidgetItem(m_tree);
            QString title = token.label.isEmpty() ? token.location : token.label;
            tokenItem->setText(0, QStringLiteral("%1 (%2)").arg(title, token.kind));
            QFont font = tokenItem->font(0);
            font.setBold(true);
            tokenItem->setFont(0, font);
            if (token.certificates.isEmpty()) {
                auto* noteItem = new QTreeWidgetItem(tokenItem); // why there is nothing to show
                noteItem->setText(0, token.note);
                QFont italic = noteItem->font(0);
                italic.setItalic(true);
                noteItem->setFont(0, italic);
            }
            for (const auto& certificate : token.certificates) {
                auto* item = new QTreeWidgetItem(tokenItem);
                const QString name = !certificate.info.commonName.isEmpty()
                                         ? certificate.info.commonName
                                         : (!certificate.label.isEmpty() ? certificate.label : certificate.info.subject);
                item->setText(0, certificate.slotName.isEmpty()
                                     ? name
                                     : QStringLiteral("%1 - %2").arg(certificate.keyId, name));
                item->setText(1, certificate.info.issuer);
                item->setText(2, dateText(certificate.info.notAfter));
                item->setText(3, stateText(certificate.info));
                item->setData(0, RowRole, m_rows.size());
                m_rows << Row{token, certificate};
            }
            tokenItem->setExpanded(true);
        }
    };
    addTokens(m_piv.tokens);
    addTokens(m_pkcs11.tokens);

    setReport(buildReport());

    QStringList status;
    if (m_pivScanned) {
        status << (m_piv.error.isEmpty() ? tr("PIV: %n token(s) read.", "", static_cast<int>(m_piv.tokens.size()))
                                         : tr("PIV: %1").arg(m_piv.error));
    }
    if (m_moduleScanned) {
        status << (m_pkcs11.error.isEmpty()
                       ? tr("PKCS#11: %n token(s) read.", "", static_cast<int>(m_pkcs11.tokens.size()))
                       : tr("PKCS#11: %1").arg(m_pkcs11.error));
    }
    status << tr("%n certificate(s) found.", "", static_cast<int>(m_rows.size()));
    m_status->setText(status.join(QStringLiteral("  |  ")));

    selectionChanged();
}

const ReportsWidgetPki::Row* ReportsWidgetPki::currentRow() const
{
    const auto items = m_tree->selectedItems();
    if (items.isEmpty()) {
        return nullptr;
    }
    const QVariant data = items.first()->data(0, RowRole);
    if (!data.isValid()) {
        return nullptr;
    }
    const int index = data.toInt();
    return (index >= 0 && index < m_rows.size()) ? &m_rows[index] : nullptr;
}

void ReportsWidgetPki::selectionChanged()
{
    const Row* row = currentRow();
    m_exportButton->setEnabled(row != nullptr);
    m_associateButton->setEnabled(row != nullptr && m_db && m_db->rootGroup());
    if (row) {
        showDetails(row);
    }
}

void ReportsWidgetPki::showDetails(const Row* row)
{
    const auto& c = row->certificate;
    const auto& t = row->token;
    QString text;
    text += tr("Certificate") + QStringLiteral("\n");
    text += QStringLiteral("  %1: %2\n").arg(tr("Subject"), c.info.subject);
    text += QStringLiteral("  %1: %2\n").arg(tr("Issuer"), c.info.issuer);
    if (c.info.isSelfSigned()) {
        text += QStringLiteral("  %1\n").arg(tr("Self-signed certificate."));
    }
    text += QStringLiteral("  %1: %2\n").arg(tr("Serial number"), c.info.serialNumber);
    text += QStringLiteral("  %1: %2 -> %3 (%4)\n")
                .arg(tr("Validity"), dateText(c.info.notBefore), dateText(c.info.notAfter), stateText(c.info));
    text += QStringLiteral("  SHA-256: %1\n\n").arg(c.info.sha256);

    text += tr("Where it is") + QStringLiteral("\n");
    text += QStringLiteral("  %1: %2\n").arg(tr("Type"), t.kind);
    text += QStringLiteral("  %1: %2\n").arg(tr("Location"), t.location);
    if (!t.label.isEmpty() && t.label != t.location) {
        text += QStringLiteral("  %1: %2\n").arg(tr("Token"), t.label);
    }
    if (!t.manufacturer.isEmpty() || !t.model.isEmpty()) {
        text += QStringLiteral("  %1: %2 %3\n").arg(tr("Maker / model"), t.manufacturer, t.model);
    }
    if (!t.serial.isEmpty()) {
        text += QStringLiteral("  %1: %2\n").arg(tr("Token serial number"), t.serial);
    }
    if (!c.slotName.isEmpty()) {
        text += QStringLiteral("  %1: %2 (%3)\n").arg(tr("PIV slot"), c.keyId, c.slotName);
    } else if (!c.keyId.isEmpty()) {
        text += QStringLiteral("  %1: %2\n").arg(tr("Object identifier"), c.keyId);
    }
    if (!c.label.isEmpty()) {
        text += QStringLiteral("  %1: %2\n").arg(tr("Label"), c.label);
    }
    if (!t.flags.isEmpty()) {
        text += QStringLiteral("  %1: %2\n").arg(tr("Token state"), t.flags.join(QStringLiteral(", ")));
    }
    m_details->setPlainText(text);
}

QString ReportsWidgetPki::buildReport() const
{
    QString text = tr("HARDWARE PKI") + QStringLiteral("\n\n");

    if (m_pivScanned) {
        text += tr("PIV (smart cards through PC/SC)") + QStringLiteral("\n");
        if (!m_piv.error.isEmpty()) {
            text += QStringLiteral("  ") + m_piv.error + QStringLiteral("\n");
        }
        for (const auto& token : m_piv.tokens) {
            text += QStringLiteral("  - %1\n").arg(token.location);
            for (const auto& c : token.certificates) {
                text += QStringLiteral("      %1 %2 | %3 | %4 | %5\n")
                            .arg(c.source, c.slotName, c.info.commonName.isEmpty() ? c.info.subject : c.info.commonName,
                                 dateText(c.info.notAfter), stateText(c.info));
            }
            if (token.certificates.isEmpty()) {
                text += QStringLiteral("      %1\n").arg(token.note);
            }
        }
        for (const auto& line : m_piv.log) {
            text += QStringLiteral("  . %1\n").arg(line);
        }
        text += QStringLiteral("\n");
    }

    if (m_moduleScanned) {
        text += tr("PKCS#11 MODULE") + QStringLiteral("\n");
        text += QStringLiteral("  %1: %2\n").arg(tr("File"), QDir::toNativeSeparators(m_pkcs11.module.path));
        text += QStringLiteral("  %1: %2\n").arg(tr("Signature"), HardwarePki::signatureText(m_pkcs11.module.signature));
        if (!m_pkcs11.module.manufacturer.isEmpty() || !m_pkcs11.module.description.isEmpty()) {
            text += QStringLiteral("  %1: %2 - %3 (Cryptoki %4, %5)\n")
                        .arg(tr("Module"),
                             m_pkcs11.module.manufacturer,
                             m_pkcs11.module.description,
                             m_pkcs11.module.cryptokiVersion,
                             m_pkcs11.module.libraryVersion);
        }
        if (!m_pkcs11.error.isEmpty()) {
            text += QStringLiteral("  %1: %2\n").arg(tr("Error"), m_pkcs11.error);
        }
        for (const auto& token : m_pkcs11.tokens) {
            text += QStringLiteral("  - %1 | %2 %3 | %4\n")
                        .arg(token.label, token.manufacturer, token.model, token.location);
            if (!token.flags.isEmpty()) {
                text += QStringLiteral("      %1\n").arg(token.flags.join(QStringLiteral(", ")));
            }
            for (const auto& c : token.certificates) {
                text += QStringLiteral("      %1 | %2 | %3 | %4\n")
                            .arg(c.label.isEmpty() ? c.info.commonName : c.label, c.info.subject,
                                 dateText(c.info.notAfter), stateText(c.info));
            }
            if (token.certificates.isEmpty()) {
                text += QStringLiteral("      %1\n").arg(token.note);
            }
        }
        for (const auto& line : m_pkcs11.log) {
            text += QStringLiteral("  . %1\n").arg(line);
        }
        text += QStringLiteral("\n");
    }

    text += tr("LIMITS") + QStringLiteral("\n");
    text += tr("Only public objects are read. A certificate protected by the PIN is not shown, and no private key "
               "is ever read or used. A signature state is a local, informative check, not a trust decision.")
            + QStringLiteral("\n");
    return text;
}

void ReportsWidgetPki::setReport(const QString& text)
{
    m_text = text;
    m_copyButton->setEnabled(!text.isEmpty());
    m_details->setPlainText(text); // until a certificate is selected
}

void ReportsWidgetPki::refreshAssociations()
{
    m_associated->clear();
    if (!m_db) {
        return;
    }
    for (const auto& association : HardwarePki::associations(m_db.data())) {
        auto* item = new QTreeWidgetItem(m_associated);
        item->setText(0, association.entry->title());
        item->setText(1, association.tokenLabel.isEmpty() ? association.location : association.tokenLabel);
        item->setText(2, dateText(association.info.notAfter));
        item->setText(3, stateText(association.info));
    }
}

void ReportsWidgetPki::associateSelected()
{
    const Row* row = currentRow();
    if (!row || !m_db || !m_db->rootGroup()) {
        return;
    }

    // choose the entry: a new one, or an existing one. Each label is unique (a number is added to identical
    // labels) and maps to the entry UUID, never to a pointer: the dialogs below run nested event loops during
    // which the database can be reloaded or changed, so the entry is looked up again after each of them.
    QStringList names;
    QHash<QString, QUuid> uuidByName;
    names << tr("(new entry)");
    auto all = m_db->rootGroup()->entriesRecursive(false);
    std::stable_sort(all.begin(), all.end(), [](const Entry* a, const Entry* b) {
        return a->title().compare(b->title(), Qt::CaseInsensitive) < 0;
    });
    for (Entry* entry : all) {
        if (entry->isRecycled()) {
            continue;
        }
        const QString base =
            QStringLiteral("%1 / %2").arg(entry->group() ? entry->group()->hierarchy().join(QStringLiteral(" / ")) : QString(),
                                          entry->title());
        QString label = base;
        for (int n = 2; uuidByName.contains(label) || label == names.first(); ++n) {
            label = QStringLiteral("%1 (%2)").arg(base).arg(n);
        }
        names << label;
        uuidByName.insert(label, entry->uuid());
    }
    const auto liveEntry = [this](const QUuid& uuid) -> Entry* {
        return (m_db && m_db->rootGroup() && !uuid.isNull()) ? m_db->rootGroup()->findEntryByUuid(uuid) : nullptr;
    };

    bool ok = false;
    const QString chosen = QInputDialog::getItem(this,
                                                 tr("Associate with an entry"),
                                                 tr("Entry to associate with this certificate. Only public data is "
                                                    "stored (no PIN, no key):"),
                                                 names,
                                                 0,
                                                 false,
                                                 &ok);
    if (!ok) {
        return;
    }
    const bool newEntry = (chosen == names.first());
    const QUuid targetUuid = uuidByName.value(chosen);
    Entry* target = newEntry ? nullptr : liveEntry(targetUuid);
    row = currentRow(); // the scan result may also have changed during the dialog
    if ((!newEntry && !target) || !row || !m_db || !m_db->rootGroup()) {
        QMessageBox::warning(this, tr("Associate with an entry"), tr("The database changed: try again."));
        return;
    }

    QString error;
    Entry* result = HardwarePki::associate(m_db.data(), target, row->token, row->certificate, false, &error);
    if (!result && target && HardwarePki::isAssociated(target)) {
        const auto answer = QMessageBox::question(
            this,
            tr("Associate with an entry"),
            tr("This entry is already associated with another certificate. Replace the association? The "
               "previous state stays in the history of the entry."),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer == QMessageBox::Yes) {
            target = liveEntry(targetUuid);
            row = currentRow();
            if (!target || !row) {
                QMessageBox::warning(this, tr("Associate with an entry"), tr("The database changed: try again."));
                return;
            }
            result = HardwarePki::associate(m_db.data(), target, row->token, row->certificate, true, &error);
        } else {
            return;
        }
    }
    if (!result) {
        QMessageBox::warning(this, tr("Associate with an entry"), error);
        return;
    }
    refreshAssociations();
    m_status->setText(tr("Certificate associated with the entry \"%1\".").arg(result->title()));
}

void ReportsWidgetPki::exportSelected()
{
    const Row* row = currentRow();
    if (!row) {
        return;
    }
    const QString suggested = (row->certificate.info.commonName.isEmpty() ? QStringLiteral("certificate")
                                                                          : row->certificate.info.commonName)
                              + QStringLiteral(".cer");
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save the certificate"), suggested, tr("Certificate (*.cer);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(row->certificate.der) != row->certificate.der.size()) {
        QMessageBox::warning(this, tr("Save the certificate"), tr("The file cannot be written."));
        return;
    }
    m_status->setText(tr("Public certificate saved: %1").arg(QDir::toNativeSeparators(path)));
}

void ReportsWidgetPki::copyReport()
{
    // the diagnostic holds only public data: generic text
    Clipboard::instance()->setText(m_text, true, Clipboard::Kind::Text);
}
