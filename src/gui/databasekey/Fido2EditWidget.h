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

#ifndef KEEGO_FIDO2EDITWIDGET_H
#define KEEGO_FIDO2EDITWIDGET_H

#include <QByteArray>
#include <QPointer>

#include "KeyComponentWidget.h"
#include "keys/fido2/Fido2Keyring.h"

class QCheckBox;
class QLabel;
class QLineEdit;

/**
 * Database key component "FIDO2 security key" (Feitian, YubiKey, ...). See Fido2Keyring for the design.
 *
 * - first enrolment: creates the database-wide key component and wraps it for this key;
 * - "change" on an already protected database: enrols an additional (backup) key;
 * - "remove": the key component is dropped by the caller (the database is re-encrypted without it).
 *
 * The enrolment talks to the hardware (touch / PIN / fingerprint). It runs in validate(), like the
 * YubiKey widget does its test challenge, so that errors can be reported before the key is changed.
 */
class Fido2EditWidget : public KeyComponentWidget
{
    Q_OBJECT

public:
    explicit Fido2EditWidget(QWidget* parent = nullptr);
    Q_DISABLE_COPY(Fido2EditWidget);
    ~Fido2EditWidget() override;

    /** Current state of the database (call with empty data when it has no FIDO2 key). */
    void setExisting(const Fido2KeyData& data, const QByteArray& component);

    bool addToCompositeKey(QSharedPointer<CompositeKey> key) override;
    bool validate(QString& errorMessage) const override;

    /** Record to store in the database public custom data after a successful validate(). */
    Fido2KeyData pendingData() const;

    /** The database as loaded (record, possibly in "key alone" mode). */
    Fido2KeyData existingData() const;
    bool existingKeyOnly() const;
    /** First enrolment only: the user asked to open the database with the key alone (password = recovery). */
    bool keyOnlyRequested() const;

    /** Overwrite the secret key material this widget keeps while the settings page is open. */
    void clearSecrets();

protected:
    QWidget* componentEditWidget() override;
    void initComponentEditWidget(QWidget* widget) override;
    void initComponent() override;

private:
    QString existingKeysText() const;

    QPointer<QWidget> m_editWidget;
    QPointer<QLineEdit> m_labelEdit;
    QPointer<QLabel> m_infoLabel;
    QPointer<QCheckBox> m_keyOnlyCheck;

    Fido2KeyData m_existing;
    QByteArray m_existingComponent;

    // result of the last successful enrolment (filled by validate())
    mutable Fido2KeyData m_pending;
    mutable QByteArray m_pendingComponent;
    mutable bool m_hasPending = false;
    mutable bool m_busy = false; // the hardware enrolment is running (guards against re-entrant saves)
};

#endif // KEEGO_FIDO2EDITWIDGET_H
