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

#ifndef KEEGO_FIDO2WINDOWSBACKEND_H
#define KEEGO_FIDO2WINDOWSBACKEND_H

#include <QtGlobal>

#ifdef Q_OS_WIN

#include "keys/fido2/Fido2Backend.h"

/**
 * FIDO2 backend using the Windows WebAuthn API (webauthn.dll). It does not need administrator
 * rights: Windows talks to the key and shows its own PIN / fingerprint / touch dialog.
 * Requires Windows 10 1903+ (hmac-secret with raw salts needs WebAuthn API version 6+; checked at runtime).
 */
class Fido2WindowsBackend : public Fido2Backend
{
public:
    /**
     * @param parentWindow native window handle (HWND) that owns the Windows security dialog, or 0
     * @param requireUserVerification require PIN/fingerprint in addition to presence (recommended)
     */
    explicit Fido2WindowsBackend(quintptr parentWindow = 0, bool requireUserVerification = true);

    bool isAvailable(QString* error = nullptr) const;

    // Full path of the webauthn.dll that was loaded (always from the Windows system directory), or empty
    static QString loadedLibraryPath();

    bool makeCredential(const QString& rpId,
                        const QString& userLabel,
                        QByteArray& credentialId,
                        QString* error) override;
    bool hmacSecret(const QString& rpId,
                    const QByteArray& credentialId,
                    const QByteArray& salt,
                    QByteArray& secret,
                    QString* error) override;

private:
    quintptr m_parent;
    bool m_requireUv;
};

#endif // Q_OS_WIN
#endif // KEEGO_FIDO2WINDOWSBACKEND_H
