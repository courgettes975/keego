/*
 *  Copyright (C) 2025 KeePassXC Team <team@keepassxc.org>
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

#include "DatabaseSettingsWidgetDatabaseKey.h"

#include "core/Config.h"
#include "core/Database.h"
#include "core/PasswordHealth.h"
#include "gui/MessageBox.h"
#include "gui/databasekey/Fido2EditWidget.h"
#include "gui/databasekey/KeyFileEditWidget.h"
#include "gui/databasekey/PasswordEditWidget.h"
#include "gui/databasekey/YubiKeyEditWidget.h"
#include "keys/ChallengeResponseKey.h"
#include "keys/FileKey.h"
#include "keys/PasswordKey.h"
#include "keys/fido2/Fido2Keyring.h"
#include "quickunlock/QuickUnlockInterface.h"

#include <QApplication>
#include <QCheckBox>
#include <QLayout>
#include <QPushButton>

DatabaseSettingsWidgetDatabaseKey::DatabaseSettingsWidgetDatabaseKey(QWidget* parent)
    : DatabaseSettingsWidget(parent)
    , m_additionalKeyOptionsToggle(new QPushButton(tr("Add additional protection…"), this))
    , m_additionalKeyOptions(new QWidget(this))
    , m_passwordEditWidget(new PasswordEditWidget(this))
    , m_keyFileEditWidget(new KeyFileEditWidget(this))
    , m_yubiKeyEditWidget(new YubiKeyEditWidget(this))
    , m_fido2EditWidget(new Fido2EditWidget(this))
    , m_keyOnlyCheck(new QCheckBox(tr("Open the database with the security key alone (no password to type)"), this))
{
    auto* vbox = new QVBoxLayout(this);
    vbox->setSizeConstraint(QLayout::SetMinimumSize);
    vbox->setSpacing(20);

    // Primary password option
    vbox->addWidget(m_passwordEditWidget);

    // KEEGO: security key (FIDO2: Feitian K49, YubiKey...) in plain view, not hidden under the extra protections
    vbox->addWidget(m_fido2EditWidget);
    m_keyOnlyCheck->setToolTip(tr("The key and its PIN open the database; the password above, if any, only serves as "
                                  "recovery if the key is lost or broken. Without a password the database cannot be "
                                  "recovered without the key. Not compatible with a key file or a YubiKey "
                                  "challenge-response."));
    vbox->addWidget(m_keyOnlyCheck);
    connect(m_keyOnlyCheck, SIGNAL(toggled(bool)), SLOT(markDirty()));

    // Additional key options
    m_additionalKeyOptionsToggle->setObjectName("additionalKeyOptionsToggle");
    vbox->addWidget(m_additionalKeyOptionsToggle);
    vbox->addWidget(m_additionalKeyOptions);
    vbox->setSizeConstraint(QLayout::SetMinimumSize);
    m_additionalKeyOptions->setLayout(new QVBoxLayout());
    m_additionalKeyOptions->layout()->setContentsMargins(0, 0, 0, 0);
    m_additionalKeyOptions->layout()->setSpacing(20);
    m_additionalKeyOptions->layout()->addWidget(m_keyFileEditWidget);
    m_additionalKeyOptions->layout()->addWidget(m_yubiKeyEditWidget);
    m_additionalKeyOptions->setVisible(false);

    connect(m_additionalKeyOptionsToggle, SIGNAL(clicked()), SLOT(showAdditionalKeyOptions()));

    vbox->addStretch();
    setLayout(vbox);
}

DatabaseSettingsWidgetDatabaseKey::~DatabaseSettingsWidgetDatabaseKey() = default;

void DatabaseSettingsWidgetDatabaseKey::loadSettings(QSharedPointer<Database> db)
{
    DatabaseSettingsWidget::loadSettings(db);

    // KEEGO: tell the FIDO2 widget which keys (if any) already protect this database
    {
        Fido2KeyData fido2Data;
        QByteArray fido2Component;
        if (Fido2KeyData::read(m_db->publicCustomData(), fido2Data, nullptr) && m_db->key()) {
            for (const auto& key : m_db->key()->keys()) {
                if (key->uuid() == Fido2ComponentKey::UUID) {
                    fido2Component = key->rawKey();
                }
            }
        }
        m_fido2EditWidget->setExisting(fido2Data, fido2Component);
        const bool blocked = m_keyOnlyCheck->blockSignals(true);
        m_keyOnlyCheck->setChecked(fido2Data.isEnrolled() && fido2Data.keyOnly);
        m_keyOnlyCheck->blockSignals(blocked);
    }

    if (!m_db->key() || m_db->key()->isEmpty()) {
        // Database has no key, we are about to add a new one
        m_passwordEditWidget->changeVisiblePage(KeyComponentWidget::Page::Edit);
        // Focus won't work until the UI settles
        QTimer::singleShot(0, m_passwordEditWidget, SLOT(setFocus()));
    } else {
        bool hasAdditionalKeys = false;
        for (const auto& key : m_db->key()->keys()) {
            if (key->uuid() == PasswordKey::UUID) {
                m_passwordEditWidget->setComponentAdded(true);
            } else if (key->uuid() == FileKey::UUID) {
                m_keyFileEditWidget->setComponentAdded(true);
                hasAdditionalKeys = true;
            } else if (key->uuid() == Fido2ComponentKey::UUID) {
                m_fido2EditWidget->setComponentAdded(true);
            }
        }

        for (const auto& key : m_db->key()->challengeResponseKeys()) {
            if (key->uuid() == ChallengeResponseKey::UUID) {
                m_yubiKeyEditWidget->setComponentAdded(true);
                hasAdditionalKeys = true;
            }
        }

        setAdditionalKeyOptionsVisible(hasAdditionalKeys);
    }

    connect(m_passwordEditWidget->findChild<QPushButton*>("removeButton"), SIGNAL(clicked()), SLOT(markDirty()));
    connect(m_keyFileEditWidget->findChild<QPushButton*>("removeButton"), SIGNAL(clicked()), SLOT(markDirty()));
    connect(m_yubiKeyEditWidget->findChild<QPushButton*>("removeButton"), SIGNAL(clicked()), SLOT(markDirty()));
    connect(m_fido2EditWidget->findChild<QPushButton*>("removeButton"), SIGNAL(clicked()), SLOT(markDirty()));
}

void DatabaseSettingsWidgetDatabaseKey::initialize()
{
    bool blocked = blockSignals(true);
    m_passwordEditWidget->setComponentAdded(false);
    m_keyFileEditWidget->setComponentAdded(false);
    m_yubiKeyEditWidget->setComponentAdded(false);
    m_fido2EditWidget->setComponentAdded(false);
    m_fido2EditWidget->clearSecrets(); // do not keep the FIDO2 key component in memory once the page is done
    blockSignals(blocked);
}

void DatabaseSettingsWidgetDatabaseKey::uninitialize()
{
}

bool DatabaseSettingsWidgetDatabaseKey::saveSettings()
{
    m_isDirty |= (m_passwordEditWidget->visiblePage() == KeyComponentWidget::Page::Edit);
    m_isDirty |= (m_keyFileEditWidget->visiblePage() == KeyComponentWidget::Page::Edit);
    m_isDirty |= (m_yubiKeyEditWidget->visiblePage() == KeyComponentWidget::Page::Edit);
    m_isDirty |= (m_fido2EditWidget->visiblePage() == KeyComponentWidget::Page::Edit);

    if (m_db->key() && !m_db->key()->isEmpty() && !m_isDirty) {
        // Key unchanged
        return true;
    }

    auto newKey = QSharedPointer<CompositeKey>::create();

    QSharedPointer<Key> oldPasswordKey;
    QSharedPointer<Key> oldFileKey;
    QSharedPointer<Key> oldFido2Key;
    QSharedPointer<ChallengeResponseKey> oldChallengeResponse;

    for (const auto& key : m_db->key()->keys()) {
        if (key->uuid() == PasswordKey::UUID) {
            oldPasswordKey = key;
        } else if (key->uuid() == FileKey::UUID) {
            oldFileKey = key;
        } else if (key->uuid() == Fido2ComponentKey::UUID) {
            oldFido2Key = key;
        }
    }

    for (const auto& key : m_db->key()->challengeResponseKeys()) {
        if (key->uuid() == ChallengeResponseKey::UUID) {
            oldChallengeResponse = key;
        }
    }

    // KEEGO: "key alone" mode. The FIDO2 key replaces the password in the database key; the password only
    // stays as a recovery way (it wraps the FIDO2 component, see Fido2PasswordWrap).
    const auto fido2Page = m_fido2EditWidget->visiblePage();
    const bool fido2Present = fido2Page != KeyComponentWidget::Page::AddNew; // a key stays or is being added
    const bool wantKeyOnly = fido2Present && m_keyOnlyCheck->isChecked();
    const bool existingKeyOnly = m_fido2EditWidget->existingKeyOnly();
    const bool passwordEmpty = m_passwordEditWidget->visiblePage() == KeyComponentWidget::Page::AddNew
                               || (m_passwordEditWidget->visiblePage() == KeyComponentWidget::Page::Edit
                                   && m_passwordEditWidget->isEmpty());
    // an existing "key alone" database keeps its recovery password unless a new one is typed
    const bool keepRecoveryPassword = wantKeyOnly && passwordEmpty && existingKeyOnly;
    if (wantKeyOnly && passwordEmpty && !keepRecoveryPassword) {
        // key alone without any password: there will be no recovery way, so ask first
        QScopedPointer<QMessageBox> msgBox(new QMessageBox(this));
        msgBox->setIcon(QMessageBox::Warning);
        msgBox->setWindowTitle(tr("No recovery password"));
        msgBox->setText(tr("You are about to open this database with the security key alone, without any "
                           "password. If the key is lost or broken and you have no backup key, the database can "
                           "never be opened again.\n\n"
                           "Set a password above to keep a recovery way, or continue without."));
        auto btn = msgBox->addButton(tr("Continue without recovery password"), QMessageBox::ButtonRole::AcceptRole);
        msgBox->addButton(QMessageBox::Cancel);
        msgBox->setDefaultButton(QMessageBox::Cancel);
        msgBox->layout()->setSizeConstraint(QLayout::SetMinimumSize);
        msgBox->exec();
        if (msgBox->clickedButton() != btn) {
            return false;
        }
    }

    // Show warning if database password has not been set
    if (keepRecoveryPassword || (wantKeyOnly && passwordEmpty)) {
        // key alone: the recovery password stays as it is, or was refused above
    } else if (passwordEmpty) {

        QScopedPointer<QMessageBox> msgBox(new QMessageBox(this));
        msgBox->setIcon(QMessageBox::Warning);
        msgBox->setWindowTitle(tr("No password set"));
        msgBox->setText(tr("WARNING! You have not set a password. Using a database without "
                           "a password is strongly discouraged!\n\n"
                           "Are you sure you want to continue without a password?"));
        auto btn = msgBox->addButton(tr("Continue without password"), QMessageBox::ButtonRole::AcceptRole);
        msgBox->addButton(QMessageBox::Cancel);
        msgBox->setDefaultButton(QMessageBox::Cancel);
        msgBox->layout()->setSizeConstraint(QLayout::SetMinimumSize);
        msgBox->exec();
        if (msgBox->clickedButton() != btn) {
            return false;
        }
    } else if (!addToCompositeKey(m_passwordEditWidget, newKey, oldPasswordKey)) {
        return false;
    }

    if (m_passwordEditWidget->visiblePage() == KeyComponentWidget::Page::Edit && !m_passwordEditWidget->isEmpty()) {
        // Prevent setting password with a quality less than the minimum required
        auto minQuality = qBound(0, config()->get(Config::Security_DatabasePasswordMinimumQuality).toInt(), 4);
        if (m_passwordEditWidget->getPasswordQuality() < static_cast<PasswordHealth::Quality>(minQuality)) {
            MessageBox::critical(this,
                                 tr("Weak password"),
                                 tr("The provided password does not meet the minimum quality requirement."),
                                 MessageBox::Ok,
                                 MessageBox::Ok);
            return false;
        }

        // Show warning if database password is weak or poor
        if (m_passwordEditWidget->getPasswordQuality() < PasswordHealth::Quality::Good) {
            auto dialogResult =
                MessageBox::warning(this,
                                    tr("Weak password"),
                                    tr("This is a weak password! For better protection of your secrets, "
                                       "you should choose a stronger password."),
                                    MessageBox::ContinueWithWeakPass | MessageBox::Cancel,
                                    MessageBox::Cancel);

            if (dialogResult == MessageBox::Cancel) {
                return false;
            }
        }
    }

    if (!addToCompositeKey(m_keyFileEditWidget, newKey, oldFileKey)) {
        return false;
    }

    if (!addToCompositeKey(m_yubiKeyEditWidget, newKey, oldChallengeResponse)) {
        return false;
    }

    // KEEGO: FIDO2 security key (enrols the hardware key when its page is in Edit mode)
    if (!addToCompositeKey(m_fido2EditWidget, newKey, oldFido2Key)) {
        return false;
    }

    // KEEGO: finish the "key alone" mode: the database key becomes the FIDO2 component only, and the password
    // (new, or kept from the record) is stored as recovery wrap in the public record.
    Fido2KeyData keyOnlyRecord;
    if (wantKeyOnly) {
        QSharedPointer<Key> fido2Key;
        QSharedPointer<Key> recoveryPasswordKey;
        bool incompatible = !newKey->challengeResponseKeys().isEmpty();
        for (const auto& key : newKey->keys()) {
            if (key->uuid() == Fido2ComponentKey::UUID) {
                fido2Key = key;
            } else if (key->uuid() == PasswordKey::UUID) {
                recoveryPasswordKey = key;
            } else {
                incompatible = true;
            }
        }
        if (incompatible) {
            MessageBox::critical(this,
                                 tr("Key alone mode not possible"),
                                 tr("Opening the database with the FIDO2 key alone cannot be combined with a key "
                                    "file or a YubiKey. Remove them first."),
                                 MessageBox::Ok,
                                 MessageBox::Ok);
            return false;
        }
        if (!fido2Key) {
            MessageBox::critical(this, tr("Failed to change database credentials"), tr("Unknown error"), MessageBox::Ok);
            return false;
        }

        keyOnlyRecord = (fido2Page == KeyComponentWidget::Page::Edit) ? m_fido2EditWidget->pendingData()
                                                                      : m_fido2EditWidget->existingData();
        if (recoveryPasswordKey) {
            // Argon2id stretch of the recovery password: takes a moment
            Fido2PasswordWrap wrap;
            QString wrapError;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const bool wrapped = Fido2Keyring::wrapForPassword(recoveryPasswordKey->rawKey(), fido2Key->rawKey(), wrap, &wrapError);
            QApplication::restoreOverrideCursor();
            if (!wrapped) {
                MessageBox::critical(this, tr("Failed to change database credentials"), wrapError, MessageBox::Ok);
                return false;
            }
            keyOnlyRecord.passwordWrap = wrap;
            keyOnlyRecord.keyOnly = true;
        } else if (!keepRecoveryPassword || !keyOnlyRecord.passwordWrap.isValid()) {
            // no password at all: key alone without recovery (confirmed above)
            keyOnlyRecord.passwordWrap = Fido2PasswordWrap();
        }
        keyOnlyRecord.keyOnly = true;

        // the recovery password is not part of the database key any more
        newKey = QSharedPointer<CompositeKey>::create();
        newKey->addKey(fido2Key);
    }

    if (newKey->keys().isEmpty() && newKey->challengeResponseKeys().isEmpty()) {
        MessageBox::critical(this,
                             tr("No encryption key added"),
                             tr("You must add at least one encryption key to secure your database!"),
                             MessageBox::Ok,
                             MessageBox::Ok);
        return false;
    }

    m_db->setKey(newKey, true, false, false);

    // KEEGO: keep the public FIDO2 record (credential ids and wrapped key component) in sync with the key
    if (wantKeyOnly) {
        keyOnlyRecord.write(m_db->publicCustomData());
    } else if (fido2Present && existingKeyOnly) {
        // "key alone" switched off: back to password and key, the recovery wrap is dropped
        keyOnlyRecord = (fido2Page == KeyComponentWidget::Page::Edit) ? m_fido2EditWidget->pendingData()
                                                                      : m_fido2EditWidget->existingData();
        keyOnlyRecord.keyOnly = false;
        keyOnlyRecord.passwordWrap = Fido2PasswordWrap();
        keyOnlyRecord.write(m_db->publicCustomData());
    } else if (m_fido2EditWidget->visiblePage() == KeyComponentWidget::Page::Edit) {
        m_fido2EditWidget->pendingData().write(m_db->publicCustomData());
    } else if (m_fido2EditWidget->visiblePage() == KeyComponentWidget::Page::AddNew) {
        Fido2KeyData::remove(m_db->publicCustomData());
    }

    getQuickUnlock()->reset(m_db->publicUuid());

    emit editFinished(true);
    if (m_isDirty) {
        m_db->markAsModified();
    }

    // Reset fields
    initialize();

    return true;
}

void DatabaseSettingsWidgetDatabaseKey::discard()
{
    // Reset fields
    initialize();
    emit editFinished(false);
}

void DatabaseSettingsWidgetDatabaseKey::showAdditionalKeyOptions()
{
    setAdditionalKeyOptionsVisible(true);
}

void DatabaseSettingsWidgetDatabaseKey::setAdditionalKeyOptionsVisible(bool show)
{
    m_additionalKeyOptionsToggle->setVisible(!show);
    m_additionalKeyOptions->setVisible(show);
}

bool DatabaseSettingsWidgetDatabaseKey::addToCompositeKey(KeyComponentWidget* widget,
                                                          QSharedPointer<CompositeKey>& newKey,
                                                          QSharedPointer<Key>& oldKey)
{
    if (widget->visiblePage() == KeyComponentWidget::Edit) {
        QString error = tr("Unknown error");
        if (!widget->validate(error) || !widget->addToCompositeKey(newKey)) {
            MessageBox::critical(this, tr("Failed to change database credentials"), error, MessageBox::Ok);
            return false;
        }
    } else if (widget->visiblePage() == KeyComponentWidget::LeaveOrRemove) {
        Q_ASSERT(oldKey);
        newKey->addKey(oldKey);
    }
    return true;
}

bool DatabaseSettingsWidgetDatabaseKey::addToCompositeKey(KeyComponentWidget* widget,
                                                          QSharedPointer<CompositeKey>& newKey,
                                                          QSharedPointer<ChallengeResponseKey>& oldKey)
{
    if (widget->visiblePage() == KeyComponentWidget::Edit) {
        QString error = tr("Unknown error");
        if (!widget->validate(error) || !widget->addToCompositeKey(newKey)) {
            MessageBox::critical(this, tr("Failed to change database credentials"), error, MessageBox::Ok);
            return false;
        }
    } else if (widget->visiblePage() == KeyComponentWidget::LeaveOrRemove) {
        Q_ASSERT(oldKey);
        newKey->addChallengeResponseKey(oldKey);
    }
    return true;
}

void DatabaseSettingsWidgetDatabaseKey::markDirty()
{
    m_isDirty = true;
}
