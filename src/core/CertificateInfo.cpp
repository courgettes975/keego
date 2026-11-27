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

#include "CertificateInfo.h"

#include <algorithm>

#include <QCoreApplication>
#include <QFileInfo>
#include <QSet>

#include <botan/asn1_time.h>
#include <botan/pem.h>
#include <botan/pkix_types.h>
#include <botan/x509cert.h>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace
{
    QString tr(const char* text)
    {
        return QCoreApplication::translate("CertificateParser", text);
    }

    QString fromStd(const std::string& s)
    {
        return QString::fromStdString(s);
    }

    bool fromDer(const QByteArray& der, CertificateInfo& out, QString* error)
    {
        try {
            Botan::X509_Certificate cert(
                std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(der.constData()), static_cast<size_t>(der.size())));
            out.subject = fromStd(cert.subject_dn().to_string());
            out.commonName = fromStd(cert.subject_dn().get_first_attribute("X520.CommonName"));
            out.issuer = fromStd(cert.issuer_dn().to_string());
            QByteArray serial;
            for (uint8_t b : cert.serial_number()) {
                serial.append(static_cast<char>(b));
            }
            out.serialNumber = QString::fromLatin1(serial.toHex().toUpper());
            out.sha256 = fromStd(cert.fingerprint("SHA-256"));
            out.notBefore = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(cert.not_before().time_since_epoch()), Qt::UTC);
            out.notAfter = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(cert.not_after().time_since_epoch()), Qt::UTC);
            return out.isValid();
        } catch (const std::exception&) {
            if (error) {
                *error = tr("The file is not a valid X.509 certificate.");
            }
            return false;
        }
    }

    QList<CertificateInfo> fromPem(const QByteArray& data, QString* error)
    {
        QList<CertificateInfo> result;
        const bool hasKey = data.contains("PRIVATE KEY-----");
        const QByteArray begin = "-----BEGIN CERTIFICATE-----";
        const QByteArray end = "-----END CERTIFICATE-----";
        int pos = 0;
        QSet<QString> seen;
        while (true) {
            const int b = data.indexOf(begin, pos);
            if (b < 0) {
                break;
            }
            const int e = data.indexOf(end, b);
            if (e < 0) {
                break;
            }
            const QByteArray block = data.mid(b, e + end.size() - b);
            pos = e + end.size();
            try {
                const auto der = Botan::PEM_Code::decode_check_label(std::string_view(block.constData(), block.size()),
                                                                     "CERTIFICATE");
                CertificateInfo info;
                if (fromDer(QByteArray(reinterpret_cast<const char*>(der.data()), static_cast<int>(der.size())),
                            info,
                            nullptr)
                    && !seen.contains(info.sha256)) {
                    info.format = QStringLiteral("PEM");
                    info.hasPrivateKey = hasKey;
                    seen.insert(info.sha256);
                    result << info;
                }
            } catch (const std::exception&) {
                // skip a damaged block, keep the others
            }
        }
        if (result.isEmpty() && error) {
            *error = tr("No certificate found in this PEM file.");
        }
        return result;
    }

#ifdef Q_OS_WIN
    QList<CertificateInfo> fromPkcs12(const QByteArray& data, const QString& password, QString* error)
    {
        QList<CertificateInfo> result;
        CRYPT_DATA_BLOB blob;
        blob.cbData = static_cast<DWORD>(data.size());
        blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(data.constData()));

        // In memory only: no key container is written (PKCS12_NO_PERSIST_KEY)
        const DWORD flags = PKCS12_NO_PERSIST_KEY | CRYPT_USER_KEYSET;
        std::wstring pw = password.toStdWString();
        HCERTSTORE store = PFXImportCertStore(&blob, pw.c_str(), flags);
        const DWORD firstError = store ? 0 : GetLastError();
        if (!store && password.isEmpty()) {
            store = PFXImportCertStore(&blob, nullptr, flags); // a PFX with no password may need a null password
        }
        // best-effort wipe of our copy of the password
        std::fill(pw.begin(), pw.end(), L'\0');

        if (!store) {
            if (error) {
                *error = firstError == ERROR_INVALID_PASSWORD ? tr("Wrong password, or the PKCS#12 file is damaged.")
                                                              : tr("The PKCS#12 file cannot be read.");
            }
            return result;
        }

        QSet<QString> seen;
        PCCERT_CONTEXT ctx = nullptr;
        while ((ctx = CertEnumCertificatesInStore(store, ctx)) != nullptr) {
            CertificateInfo info;
            const QByteArray der(reinterpret_cast<const char*>(ctx->pbCertEncoded), static_cast<int>(ctx->cbCertEncoded));
            if (!fromDer(der, info, nullptr) || seen.contains(info.sha256)) {
                continue;
            }
            DWORD size = 0;
            info.hasPrivateKey = CertGetCertificateContextProperty(ctx, CERT_KEY_PROV_INFO_PROP_ID, nullptr, &size)
                                 || CertGetCertificateContextProperty(ctx, CERT_KEY_CONTEXT_PROP_ID, nullptr, &size);
            info.format = QStringLiteral("PKCS#12");
            seen.insert(info.sha256);
            result << info;
        }
        CertCloseStore(store, 0);
        if (result.isEmpty() && error) {
            *error = tr("No certificate found in this PKCS#12 file.");
        }
        return result;
    }
#endif
} // namespace

qint64 CertificateInfo::daysLeft(const QDateTime& now) const
{
    const qint64 secs = now.secsTo(notAfter);
    // floor division, so that "expires in 12 hours" is 0 and "expired 1 hour ago" is -1
    qint64 days = secs / 86400;
    if (secs % 86400 < 0) {
        --days;
    }
    return days;
}

bool CertificateInfo::isExpired(const QDateTime& now) const
{
    return notAfter <= now;
}

bool CertificateParser::isSupportedFileName(const QString& fileName)
{
    static const QSet<QString> ext = {"p12", "pfx", "pem", "cer", "crt", "der"};
    return ext.contains(QFileInfo(fileName).suffix().toLower());
}

bool CertificateParser::looksLikePkcs12(const QString& fileName, const QByteArray& data)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (suffix == QLatin1String("p12") || suffix == QLatin1String("pfx")) {
        return true;
    }
#ifdef Q_OS_WIN
    CRYPT_DATA_BLOB blob;
    blob.cbData = static_cast<DWORD>(data.size());
    blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(data.constData()));
    return !data.trimmed().startsWith("-----") && PFXIsPFXBlob(&blob);
#else
    Q_UNUSED(data);
    return false;
#endif
}

QList<CertificateInfo> CertificateParser::parse(const QByteArray& data, const QString& password, QString* error)
{
    if (data.isEmpty() || data.size() > MaxFileSize) {
        if (error) {
            *error = tr("The file is empty or too large.");
        }
        return {};
    }

    if (data.trimmed().startsWith("-----BEGIN")) {
        return fromPem(data, error);
    }

#ifdef Q_OS_WIN
    if (looksLikePkcs12(QString(), data)) {
        return fromPkcs12(data, password, error);
    }
#else
    Q_UNUSED(password);
#endif

    CertificateInfo info;
    if (fromDer(data, info, error)) {
        info.format = QStringLiteral("DER");
        return {info};
    }
    return {};
}

const CertificateInfo* CertificateParser::primary(const QList<CertificateInfo>& list)
{
    for (const auto& info : list) {
        if (info.hasPrivateKey) {
            return &info;
        }
    }
    return list.isEmpty() ? nullptr : &list.first();
}
