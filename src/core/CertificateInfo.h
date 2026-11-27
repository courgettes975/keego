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

#ifndef KEEGO_CERTIFICATEINFO_H
#define KEEGO_CERTIFICATEINFO_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

/** Public data of one X.509 certificate. Never holds a private key. */
struct CertificateInfo
{
    QString subject;           // full distinguished name, e.g. "CN=host, O=Org"
    QString commonName;        // CN of the subject, may be empty
    QString issuer;            // full distinguished name of the issuer
    QString serialNumber;      // hexadecimal
    QString sha256;            // fingerprint "AA:BB:..." (SHA-256 of the DER encoding)
    QDateTime notBefore;       // UTC
    QDateTime notAfter;        // UTC
    bool hasPrivateKey = false; // the file also carries a private key (PEM block or PKCS#12 key)
    QString format;            // "PEM", "DER" or "PKCS#12"

    bool isValid() const
    {
        return !sha256.isEmpty() && notAfter.isValid();
    }
    /** Whole days until expiry (negative once expired; rounded towards minus infinity). */
    qint64 daysLeft(const QDateTime& now = QDateTime::currentDateTimeUtc()) const;
    bool isExpired(const QDateTime& now = QDateTime::currentDateTimeUtc()) const;
    bool isSelfSigned() const
    {
        return !subject.isEmpty() && subject == issuer;
    }
};

/**
 * Reads certificates from .pem, .crt, .cer, .der, .p12 and .pfx files.
 *
 * - PEM: every CERTIFICATE block is read; a private key block is only detected (hasPrivateKey), never parsed.
 * - DER: one certificate.
 * - PKCS#12 (needs the password, may be empty): Windows only, through the system crypto API, in memory:
 *   the keys are NOT persisted in any Windows key container (PKCS12_NO_PERSIST_KEY).
 * Passwords and key material are never logged.
 */
class CertificateParser
{
public:
    static constexpr int MaxFileSize = 5 * 1024 * 1024;

    static bool isSupportedFileName(const QString& fileName);
    /** True for .p12 / .pfx names or PKCS#12 content (a password may be required). */
    static bool looksLikePkcs12(const QString& fileName, const QByteArray& data);

    /** Returns the certificates found (empty on error, with a message in `error`). */
    static QList<CertificateInfo> parse(const QByteArray& data, const QString& password, QString* error);

    /** The certificate to show for a file: the one with a private key if any, else the first. */
    static const CertificateInfo* primary(const QList<CertificateInfo>& list);
};

#endif // KEEGO_CERTIFICATEINFO_H
