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

#include "Fido2EditWidget.h"

#include "ui_KeyComponentWidget.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

#include "core/AsyncTask.h"
#include <botan/mem_ops.h>
#include "keys/CompositeKey.h"
#ifdef Q_OS_WIN
#include "keys/fido2/Fido2WindowsBackend.h"
#endif

Fido2EditWidget::Fido2EditWidget(QWidget* parent)
    : KeyComponentWidget(parent)
{
    initComponent();
}

Fido2EditWidget::~Fido2EditWidget() = default;

void Fido2EditWidget::setExisting(const Fido2KeyData& data, const QByteArray& component)
{
    m_existing = data;
    m_existingComponent = component;
    m_hasPending = false;
    m_pending = Fido2KeyData();
    m_pendingComponent.clear();
}

Fido2KeyData Fido2EditWidget::pendingData() const
{
    return m_pending;
}

Fido2KeyData Fido2EditWidget::existingData() const
{
    return m_existing;
}

bool Fido2EditWidget::existingKeyOnly() const
{
    return m_existing.isEnrolled() && m_existing.keyOnly;
}

bool Fido2EditWidget::keyOnlyRequested() const
{
    return m_keyOnlyCheck && m_keyOnlyCheck->isChecked() && !m_existing.isEnrolled();
}

void Fido2EditWidget::clearSecrets()
{
    for (auto* secret : {&m_existingComponent, &m_pendingComponent}) {
        if (!secret->isEmpty()) {
            Botan::secure_scrub_memory(secret->data(), static_cast<size_t>(secret->size()));
        }
        secret->clear();
    }
    m_existing = Fido2KeyData();
    m_pending = Fido2KeyData();
    m_hasPending = false;
}

QString Fido2EditWidget::existingKeysText() const
{
    QStringList labels;
    for (const auto& c : m_existing.credentials) {
        labels << (c.label.isEmpty() ? tr("(unnamed key)") : c.label);
    }
    return labels.join(QStringLiteral(", "));
}

bool Fido2EditWidget::addToCompositeKey(QSharedPointer<CompositeKey> key)
{
    // The hardware enrolment was done by validate()
    if (!m_hasPending || m_pendingComponent.size() != Fido2Keyring::ComponentSize) {
        return false;
    }
    key->addKey(QSharedPointer<Fido2ComponentKey>::create(m_pendingComponent));
    return true;
}

bool Fido2EditWidget::validate(QString& errorMessage) const
{
    if (m_busy) {
        errorMessage = tr("A FIDO2 operation is already in progress.");
        return false;
    }
    struct BusyGuard
    {
        bool& flag;
        explicit BusyGuard(bool& f)
            : flag(f)
        {
            flag = true;
        }
        ~BusyGuard()
        {
            flag = false;
        }
    } busyGuard(m_busy);

    m_hasPending = false;
    m_pending = Fido2KeyData();
    m_pendingComponent.clear();

#ifdef Q_OS_WIN
    if (!m_labelEdit) {
        errorMessage = tr("Unknown error");
        return false;
    }
    auto label = m_labelEdit->text().trimmed();
    if (label.isEmpty()) {
        label = tr("FIDO2 key");
    }

    Fido2WindowsBackend backend(window() ? static_cast<quintptr>(window()->winId()) : 0);
    if (!backend.isAvailable(&errorMessage)) {
        return false;
    }

    auto data = m_existing;
    auto component = m_existingComponent;
    QString error;
    const bool additional = m_existing.isEnrolled() && component.size() == Fido2Keyring::ComponentSize;
    // Blocking hardware interaction (Windows asks for touch / PIN / fingerprint): run it off the UI thread
    const bool ok = AsyncTask::runAndWaitForFuture([&]() {
        return additional ? Fido2Keyring::enrollAdditional(backend, label, component, data, &error)
                          : Fido2Keyring::enrollFirst(backend, label, data, component, &error);
    });
    if (!ok) {
        errorMessage = error.isEmpty() ? tr("The FIDO2 key could not be enrolled.") : error;
        return false;
    }

    m_pending = data;
    m_pendingComponent = component;
    m_hasPending = true;
    return true;
#else
    errorMessage = tr("FIDO2 security keys are only supported on Windows in this version.");
    return false;
#endif
}

QWidget* Fido2EditWidget::componentEditWidget()
{
    m_editWidget = new QWidget();
    auto* layout = new QVBoxLayout(m_editWidget);
    layout->setContentsMargins(0, 0, 0, 0);

    m_infoLabel = new QLabel(m_editWidget);
    m_infoLabel->setWordWrap(true);
    m_infoLabel->setTextFormat(Qt::RichText);
    // let the text wrap to the available width instead of forcing the settings page to scroll sideways
    m_infoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::MinimumExpanding);
    m_infoLabel->setMinimumWidth(0);
    layout->addWidget(m_infoLabel);

    auto* nameLabel = new QLabel(tr("Name of this key:"), m_editWidget);
    layout->addWidget(nameLabel);
    m_labelEdit = new QLineEdit(m_editWidget);
    m_labelEdit->setMaxLength(64);
    m_labelEdit->setPlaceholderText(tr("e.g. Feitian, office"));
    layout->addWidget(m_labelEdit);

    // Key alone mode (first enrolment only): the key replaces the password, which becomes a recovery way
    m_keyOnlyCheck = new QCheckBox(tr("Open with the key alone: the password set above becomes a recovery password"),
                                   m_editWidget);
    m_keyOnlyCheck->setToolTip(tr("The database is then protected by the key and its PIN. The password only serves "
                                  "if the key is lost or broken. Not compatible with a key file or a YubiKey."));
    layout->addWidget(m_keyOnlyCheck);
    return m_editWidget;
}

void Fido2EditWidget::initComponentEditWidget(QWidget* widget)
{
    Q_UNUSED(widget);
    Q_ASSERT(m_editWidget);

    QString text;
    if (m_existing.isEnrolled()) {
        text = tr("<p>This database is already protected by: <b>%1</b>.</p>"
                  "<p>Plug in an <b>additional (backup) key</b>. When you save, Windows will ask you to touch the "
                  "key or use its PIN or fingerprint twice.</p>")
                   .arg(existingKeysText().toHtmlEscaped());
    } else {
        text = tr("<p>Plug in your FIDO2 security key (Feitian, YubiKey…). When you save, Windows will ask you to "
                  "touch the key or use its PIN or fingerprint twice.</p>"
                  "<p><b>Important:</b> add a second (backup) key afterwards. If you lose the only key, "
                  "the database can no longer be opened. A database protected this way cannot be opened with standard KeePass clients.</p>");
    }
    m_infoLabel->setText(text);
    m_keyOnlyCheck->setVisible(!m_existing.isEnrolled());
    m_keyOnlyCheck->setChecked(false);
    m_labelEdit->setFocus();
}

void Fido2EditWidget::initComponent()
{
    // These need to be set in total for each credential type for translation purposes
    m_ui->groupBox->setTitle(tr("FIDO2 security key"));
    m_ui->addButton->setText(tr("Add FIDO2 key"));
    // short texts on purpose: the page is as wide as its widest state (keep it narrow for small windows)
    m_ui->changeButton->setText(tr("Backup key…"));
    m_ui->removeButton->setText(tr("Remove FIDO2"));
    m_ui->changeOrRemoveLabel->setText(tr("FIDO2 key set"));

    // keep this text short: a long description widens the whole settings page (it scrolls sideways)
    m_ui->componentDescription->setText(
        tr("<p>Use a FIDO2 security key (Feitian, YubiKey…) as an additional factor.</p>"
           "<p>KEEGO extension: only KEEGO can open the database.</p>"));
}
