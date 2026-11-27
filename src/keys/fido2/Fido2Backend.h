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

#ifndef KEEGO_FIDO2BACKEND_H
#define KEEGO_FIDO2BACKEND_H

#include <QByteArray>
#include <QString>

/**
 * Minimal access to a FIDO2 authenticator with the CTAP2 "hmac-secret" extension.
 *
 * The cryptographic design lives in Fido2Keyring and is independent from the operating system
 * API; a backend only talks to the key. Implementations: Windows (WebAuthn API, no admin rights
 * needed), tests (in-memory fake). Linux/macOS backends (libfido2) can be added later.
 *
 * Every call may need user interaction (touch, PIN, fingerprint) and is blocking.
 */
class Fido2Backend
{
public:
    virtual ~Fido2Backend() = default;

    /**
     * Create a non-resident credential bound to rpId on the authenticator, with hmac-secret enabled.
     * Nothing is stored on the key itself apart from a counter.
     */
    virtual bool
    makeCredential(const QString& rpId, const QString& userLabel, QByteArray& credentialId, QString* error) = 0;

    /**
     * Ask the authenticator for hmac-secret(credentialId, salt). The salt is exactly 32 bytes, the
     * secret is exactly 32 bytes and is never logged by callers.
     */
    virtual bool hmacSecret(const QString& rpId,
                            const QByteArray& credentialId,
                            const QByteArray& salt,
                            QByteArray& secret,
                            QString* error) = 0;
};

#endif // KEEGO_FIDO2BACKEND_H
