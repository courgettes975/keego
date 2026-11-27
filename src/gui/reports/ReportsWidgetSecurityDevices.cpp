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

#include "ReportsWidgetSecurityDevices.h"

#include "core/SecurityDevices.h"
#include "gui/Clipboard.h"
#include "quickunlock/QuickUnlockInterface.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace
{
    using SecurityDevices::Cap;

    QString mark(Cap cap)
    {
        switch (cap) {
        case Cap::Present:
            return QStringLiteral("✓");
        case Cap::Absent:
            return QStringLiteral("✗");
        case Cap::Likely:
            return QStringLiteral("✓?");
        default:
            return QStringLiteral("?");
        }
    }
} // namespace

ReportsWidgetSecurityDevices::ReportsWidgetSecurityDevices(QWidget* parent)
    : QWidget(parent)
    , m_view(new QTextBrowser(this))
    , m_status(new QLabel(this))
    , m_scanButton(new QPushButton(tr("Scan again"), this))
    , m_copyButton(new QPushButton(tr("Copy the report"), this))
{
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Security devices of this computer. The scan is local and read-only: it sends "
                                "nothing to the keys that would need a PIN or a touch, and uses no network."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_view->setOpenLinks(false);
    layout->addWidget(m_view, 1);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto* row = new QHBoxLayout();
    row->addStretch();
    row->addWidget(m_copyButton);
    row->addWidget(m_scanButton);
    layout->addLayout(row);

    connect(m_scanButton, &QPushButton::clicked, this, &ReportsWidgetSecurityDevices::scan);
    connect(m_copyButton, &QPushButton::clicked, this, &ReportsWidgetSecurityDevices::copyReport);
    m_copyButton->setEnabled(false);
}

void ReportsWidgetSecurityDevices::loadSettings(QSharedPointer<Database>)
{
    m_view->setPlainText(tr("Click \"Scan again\" to look for security devices."));
}

void ReportsWidgetSecurityDevices::saveSettings()
{
}

QString ReportsWidgetSecurityDevices::reportText() const
{
    return m_text;
}

void ReportsWidgetSecurityDevices::scan()
{
    setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();

    QString text = tr("SECURITY DEVICES") + QStringLiteral("\n\n");
    const auto keys = SecurityDevices::scanKeys();
    for (const auto& d : keys) {
        text += d.name + (d.count > 1 ? QStringLiteral(" ×%1").arg(d.count) : QString()) + QStringLiteral("\n");
        text += QStringLiteral("  %1: %2   %3: %4   %5: %6")
                    .arg(tr("FIDO"), mark(d.fido), tr("PIV"), mark(d.piv), tr("OTP"), mark(d.otp));
        if (d.biometrics != Cap::Unknown) {
            text += QStringLiteral("   %1: %2").arg(tr("Biometrics"), mark(d.biometrics));
        }
        text += QStringLiteral("\n  %1 %2:%3")
                    .arg(d.vendor)
                    .arg(d.vendorId, 4, 16, QLatin1Char('0'))
                    .arg(d.productId, 4, 16, QLatin1Char('0'));
        if (!d.readers.isEmpty()) {
            text += QStringLiteral("  |  ") + tr("PC/SC reader: %1").arg(d.readers.join(QStringLiteral(", ")));
        }
        text += QStringLiteral("\n\n");
    }
    if (keys.isEmpty()) {
        text += tr("No USB security key found.") + QStringLiteral("\n\n");
    }

    // Diagnostic: every smart card reader seen by Windows (a key's PIV reader is matched by name)
    QString readersError;
    const auto readers = SecurityDevices::pcscReaders(&readersError);
    text += tr("PC/SC READERS") + QStringLiteral("\n");
    if (!readersError.isEmpty()) {
        text += QStringLiteral("  ") + readersError + QStringLiteral("\n");
    } else if (readers.isEmpty()) {
        text += QStringLiteral("  ") + tr("none") + QStringLiteral("\n");
    }
    for (const auto& r : readers) {
        text += QStringLiteral("  - ") + r + QStringLiteral("\n");
    }
    text += QStringLiteral("\n");

    const auto tpm = SecurityDevices::scanTpm();
    text += QStringLiteral("TPM\n  ");
    text += tpm.present ? tr("Available ✓ (version %1)").arg(tpm.version.isEmpty() ? tr("unknown") : tpm.version)
                        : tr("Not available ✗");
    text += QStringLiteral("\n\n");

    text += QStringLiteral("Windows Hello\n  ");
    const auto* quickUnlock = getQuickUnlock();
    text += (quickUnlock && quickUnlock->isAvailable()) ? tr("Available ✓") : tr("Not available ✗");
    text += QStringLiteral("\n\n");

    text += tr("HOW TO READ THIS") + QStringLiteral("\n");
    text += tr("✓ present or answering   ✗ absent   ✓? deduced from the model name only   ? cannot be determined")
            + QStringLiteral("\n");
    text += tr("FIDO means a FIDO (CTAP) interface is present; whether the key supports FIDO2 or only U2F, and "
               "biometrics, cannot be proven without administrator rights.")
            + QStringLiteral("\n");
    for (const auto& d : keys) {
        for (const auto& b : d.basis) {
            text += QStringLiteral("- %1: %2\n").arg(d.name, b);
        }
    }

    m_text = text;
    m_view->setPlainText(text);
    m_copyButton->setEnabled(true);
    m_status->setText(tr("%n key(s) found.", "", keys.size()));
    QApplication::restoreOverrideCursor();
    setEnabled(true);
}

void ReportsWidgetSecurityDevices::copyReport()
{
    // the report contains no secret: generic text
    Clipboard::instance()->setText(m_text, true, Clipboard::Kind::Text);
}
