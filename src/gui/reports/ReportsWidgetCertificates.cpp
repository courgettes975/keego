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
#include "gui/Clipboard.h"

#include <QBrush>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    constexpr int FingerprintRole = Qt::UserRole + 1;
} // namespace

ReportsWidgetCertificates::ReportsWidgetCertificates(QWidget* parent)
    : QWidget(parent)
    , m_tree(new QTreeWidget(this))
    , m_summary(new QLabel(this))
    , m_importButton(new QPushButton(tr("Import a certificate…"), this))
    , m_copyButton(new QPushButton(tr("Copy SHA-256 fingerprint"), this))
{
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("Certificates are stored as entries of this database, encrypted with it. "
                                "The file is an attachment of the entry; the password of a .p12/.pfx file is "
                                "kept in the entry's password field."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_tree->setColumnCount(6);
    m_tree->setHeaderLabels({tr("Name"), tr("Issuer"), tr("SHA-256"), tr("Expires"), tr("Days left"), tr("Key")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    layout->addWidget(m_summary);

    auto* bottom = new QHBoxLayout();
    bottom->addStretch();
    bottom->addWidget(m_copyButton);
    bottom->addWidget(m_importButton);
    layout->addLayout(bottom);

    connect(m_importButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::importCertificate);
    connect(m_copyButton, &QPushButton::clicked, this, &ReportsWidgetCertificates::copyFingerprint);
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
    m_copyButton->setEnabled(m_tree->currentItem() && m_tree->currentItem()->isSelected());
    m_importButton->setEnabled(static_cast<bool>(m_db));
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
        row->setText(1, item.info.issuer);
        // Shortened for display (first and last bytes); the full value is in the tooltip and is what gets copied
        const QString& fp = item.info.sha256;
        row->setText(2, fp.size() > 35 ? fp.left(11) + QStringLiteral("…") + fp.right(11) : fp);
        row->setToolTip(2, fp);
        row->setText(3, QLocale().toString(item.info.notAfter.toLocalTime(), QLocale::ShortFormat));
        row->setText(4, item.info.isExpired() ? tr("Expired") : QString::number(days));
        row->setText(5, item.info.hasPrivateKey ? tr("Yes") : tr("No"));
        row->setData(0, FingerprintRole, item.info.sha256);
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
        m_summary->setText(tr("No certificate in this database. Use \"Import a certificate…\"."));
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

void ReportsWidgetCertificates::importCertificate()
{
    if (!m_db) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this,
        tr("Import a certificate"),
        QString(),
        tr("Certificates (*.p12 *.pfx *.pem *.crt *.cer *.der);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }

    QFile f(path);
    QByteArray data;
    if (f.open(QIODevice::ReadOnly) && f.size() <= CertificateParser::MaxFileSize) {
        data = f.readAll();
    }

    QString password;
    if (CertificateParser::looksLikePkcs12(path, data)) {
        bool ok = false;
        password = QInputDialog::getText(this,
                                         tr("PKCS#12 password"),
                                         tr("Password of the .p12/.pfx file (leave empty if none):"),
                                         QLineEdit::Password,
                                         QString(),
                                         &ok);
        if (!ok) {
            return;
        }
    }

    QString error;
    auto* entry = CertificateVault::importData(m_db.data(), nullptr, path, data, password, &error);
    password.fill(QLatin1Char('\0')); // best effort
    if (!entry) {
        QMessageBox::warning(this, tr("Import a certificate"), error);
        return;
    }
    refresh();
}
