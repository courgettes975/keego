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
            // Only the certificate itself, as Botan encodes it (the bytes its SHA-256 fingerprint covers).
            // Botan ignores data after the certificate SEQUENCE: keeping the input as-is would carry those bytes
            // (for example a concatenated private key) into "certificate only" exports.
            const auto encoded = cert.BER_encode();
            out.der = QByteArray(reinterpret_cast<const char*>(encoded.data()), static_cast<qsizetype>(encoded.size()));
            return out.isValid();
        } catch (const std::exception&) {
            if (error) {
                *error = tr("The file is not a valid X.509 certificate.");
            }
            return false;
        }
    }

    // --- minimal DER reader, only used to pull the certificates out of a PKCS#7 / CMS "certs-only" file ---

    struct Tlv
    {
        quint8 tag = 0;
        qsizetype start = 0;   // offset of the tag byte
        qsizetype content = 0; // offset of the content
        qsizetype length = 0;  // content length
        qsizetype end() const
        {
            return content + length;
        }
    };

    bool nextTlv(const QByteArray& d, qsizetype pos, qsizetype limit, Tlv& t)
    {
        if (pos + 2 > limit) {
            return false;
        }
        const auto* p = reinterpret_cast<const quint8*>(d.constData());
        t.start = pos;
        t.tag = p[pos];
        if ((t.tag & 0x1f) == 0x1f) {
            return false; // multi-byte tags do not occur in these structures
        }
        qsizetype len = p[pos + 1];
        qsizetype header = 2;
        if (len & 0x80) {
            const int n = len & 0x7f;
            if (n == 0 || n > 4 || pos + 2 + n > limit) {
                return false; // indefinite (BER) or oversized length: not supported
            }
            len = 0;
            for (int i = 0; i < n; ++i) {
                len = (len << 8) | p[pos + 2 + i];
            }
            header += n;
        }
        t.content = pos + header;
        t.length = len;
        return len >= 0 && t.end() <= limit;
    }

    QList<Tlv> children(const QByteArray& d, const Tlv& parent)
    {
        QList<Tlv> list;
        qsizetype pos = parent.content;
        Tlv t;
        while (pos < parent.end() && nextTlv(d, pos, parent.end(), t)) {
            list << t;
            pos = t.end();
        }
        return list;
    }

    // DER of every certificate of a PKCS#7 SignedData (OID 1.2.840.113549.1.7.2)
    QList<QByteArray> pkcs7Certificates(const QByteArray& data)
    {
        QList<QByteArray> certs;
        static const QByteArray signedDataOid = QByteArray::fromHex("2a864886f70d010702");
        Tlv top;
        if (!nextTlv(data, 0, data.size(), top) || top.tag != 0x30) {
            return certs;
        }
        const auto parts = children(data, top); // contentType, [0] content
        if (parts.size() < 2 || parts[0].tag != 0x06 || data.mid(parts[0].content, parts[0].length) != signedDataOid
            || parts[1].tag != 0xa0) {
            return certs;
        }
        const auto wrapper = children(data, parts[1]);
        if (wrapper.isEmpty() || wrapper[0].tag != 0x30) {
            return certs;
        }
        for (const auto& field : children(data, wrapper[0])) { // SignedData fields
            if (field.tag == 0xa0) { // [0] IMPLICIT SET OF Certificate
                for (const auto& cert : children(data, field)) {
                    if (cert.tag == 0x30) { // skip other certificate choices (attribute certificates...)
                        certs << data.mid(cert.start, cert.end() - cert.start);
                    }
                }
            }
        }
        return certs;
    }

    void addCertificate(const QByteArray& der, const QString& format, bool hasKey, QSet<QString>& seen, QList<CertificateInfo>& out)
    {
        CertificateInfo info;
        if (fromDer(der, info, nullptr) && !seen.contains(info.sha256)) {
            info.format = format;
            info.hasPrivateKey = hasKey;
            seen.insert(info.sha256);
            out << info;
        }
    }

    // Length of the first DER element (certificate), to drop the trailing data of "TRUSTED CERTIFICATE" blocks
    QByteArray firstDerElement(const QByteArray& der)
    {
        Tlv t;
        if (nextTlv(der, 0, der.size(), t) && t.tag == 0x30) {
            return der.left(t.end());
        }
        return der;
    }

    QList<CertificateInfo> fromPem(const QByteArray& data, QString* error)
    {
        QList<CertificateInfo> result;
        const bool hasKey = data.contains("PRIVATE KEY-----");
        const QByteArray begin = "-----BEGIN ";
        QSet<QString> seen;
        int pos = 0;
        // Text before, between or after the blocks (openssl "Bag Attributes", "-text" output...) is ignored
        while (true) {
            const int b = data.indexOf(begin, pos);
            if (b < 0) {
                break;
            }
            const int labelEnd = data.indexOf("-----", b + begin.size());
            if (labelEnd < 0) {
                break;
            }
            const QByteArray label = data.mid(b + begin.size(), labelEnd - (b + begin.size()));
            const QByteArray endMarker = "-----END " + label + "-----";
            const int e = data.indexOf(endMarker, labelEnd);
            if (e < 0) {
                break;
            }
            const QByteArray block = data.mid(b, e + endMarker.size() - b);
            pos = e + endMarker.size();

            const bool isCert = label == "CERTIFICATE" || label == "TRUSTED CERTIFICATE" || label == "X509 CERTIFICATE";
            const bool isPkcs7 = label == "PKCS7" || label == "CMS";
            if (!isCert && !isPkcs7) {
                continue; // private keys, requests, CRLs... are neither read nor stored in the attributes
            }
            try {
                std::string decodedLabel;
                const auto der = Botan::PEM_Code::decode(std::string_view(block.constData(), block.size()), decodedLabel);
                const QByteArray bytes(reinterpret_cast<const char*>(der.data()), static_cast<int>(der.size()));
                if (isCert) {
                    addCertificate(firstDerElement(bytes), QStringLiteral("PEM"), hasKey, seen, result);
                } else {
                    for (const auto& c : pkcs7Certificates(bytes)) {
                        addCertificate(c, QStringLiteral("PKCS#7"), false, seen, result);
                    }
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
    static const QSet<QString> ext = {"p12", "pfx", "pem", "cer", "crt", "cert", "der", "p7b", "p7c"};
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

    // PEM, possibly with text before the first block (openssl output, comments)
    if (data.contains("-----BEGIN ")) {
        return fromPem(data, error);
    }

#ifdef Q_OS_WIN
    if (looksLikePkcs12(QString(), data)) {
        return fromPkcs12(data, password, error);
    }
#else
    Q_UNUSED(password);
#endif

    // PKCS#7 / .p7b (DER): a list of certificates
    if (data.size() > 1 && static_cast<quint8>(data[0]) == 0x30) {
        QList<CertificateInfo> list;
        QSet<QString> seen;
        for (const auto& der : pkcs7Certificates(data)) {
            addCertificate(der, QStringLiteral("PKCS#7"), false, seen, list);
        }
        if (!list.isEmpty()) {
            return list;
        }
    }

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
