// KEEGO iOS: reads what a one-time code QR code says (see OtpQr.h).

#include "OtpQr.h"

#include "core/Totp.h"

#include <QByteArray>
#include <QObject>
#include <QSharedPointer>
#include <QUrl>
#include <QUrlQuery>

namespace
{
    // Base32 (RFC 4648, no padding). The core's Base32::encode sign-extends bytes above 0x7F, so it cannot be used
    // for a binary secret.
    QString base32(const QByteArray& data)
    {
        static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
        QString out;
        quint32 buffer = 0;
        int bits = 0;
        for (const char c : data) {
            buffer = (buffer << 8) | quint8(c);
            bits += 8;
            while (bits >= 5) {
                out += QLatin1Char(alphabet[(buffer >> (bits - 5)) & 31]);
                bits -= 5;
            }
        }
        if (bits > 0) {
            out += QLatin1Char(alphabet[(buffer << (5 - bits)) & 31]);
        }
        return out;
    }

    // protobuf reader: just what the Google Authenticator export needs
    struct Reader
    {
        const QByteArray& data;
        int pos = 0;

        bool atEnd() const { return pos >= data.size(); }

        bool varint(quint64* value)
        {
            quint64 result = 0;
            for (int shift = 0; shift < 64 && pos < data.size(); shift += 7) {
                const quint8 byte = quint8(data.at(pos++));
                result |= quint64(byte & 0x7F) << shift;
                if (!(byte & 0x80)) {
                    *value = result;
                    return true;
                }
            }
            return false;
        }

        // next field: number and wire type, then its value (varint) or its bytes (length delimited)
        bool field(int* number, quint64* varintValue, QByteArray* bytes, bool* isBytes)
        {
            quint64 key = 0;
            if (!varint(&key)) {
                return false;
            }
            *number = int(key >> 3);
            const int wire = int(key & 7);
            *isBytes = false;
            if (wire == 0) {
                return varint(varintValue);
            }
            if (wire == 2) {
                quint64 length = 0;
                if (!varint(&length) || length > quint64(data.size() - pos)) {
                    return false;
                }
                *bytes = data.mid(pos, int(length));
                pos += int(length);
                *isBytes = true;
                return true;
            }
            if (wire == 1) { // 64 bit
                pos += 8;
                return pos <= data.size();
            }
            if (wire == 5) { // 32 bit
                pos += 4;
                return pos <= data.size();
            }
            return false;
        }
    };

    OtpQr::Account makeAccount(const QString& issuer, const QString& account, const QByteArray& secret, int algorithm,
                               int digits)
    {
        static const char* const algorithms[] = {"SHA1", "SHA1", "SHA256", "SHA512", "MD5"};
        QString uri = QStringLiteral("otpauth://totp/");
        const QString label = issuer.isEmpty() ? account : issuer + QLatin1Char(':') + account;
        uri += QString::fromLatin1(QUrl::toPercentEncoding(label));
        uri += QStringLiteral("?secret=") + base32(secret);
        if (!issuer.isEmpty()) {
            uri += QStringLiteral("&issuer=") + QString::fromLatin1(QUrl::toPercentEncoding(issuer));
        }
        if (algorithm >= 1 && algorithm <= 3) {
            uri += QStringLiteral("&algorithm=") + QLatin1String(algorithms[algorithm]);
        }
        uri += QStringLiteral("&digits=") + QString::number(digits == 2 ? 8 : 6);
        uri += QStringLiteral("&period=30");
        OtpQr::Account out;
        out.uri = uri;
        out.issuer = issuer;
        out.account = account;
        return out;
    }

    QList<OtpQr::Account> parseMigration(const QUrl& url, QString* error)
    {
        const QString data = QUrlQuery(url).queryItemValue(QStringLiteral("data"), QUrl::FullyDecoded);
        const QByteArray payload = QByteArray::fromBase64(data.toLatin1(), QByteArray::Base64Encoding
                                                                               | QByteArray::AbortOnBase64DecodingErrors);
        if (payload.isEmpty()) {
            *error = QObject::tr("This Google Authenticator export cannot be read.");
            return {};
        }
        QList<OtpQr::Account> accounts;
        int hotp = 0;
        Reader top{payload};
        while (!top.atEnd()) {
            int number = 0;
            quint64 value = 0;
            QByteArray bytes;
            bool isBytes = false;
            if (!top.field(&number, &value, &bytes, &isBytes)) {
                *error = QObject::tr("This Google Authenticator export cannot be read.");
                return {};
            }
            if (number != 1 || !isBytes) {
                continue; // version, batch information
            }
            QByteArray secret;
            QString name;
            QString issuer;
            quint64 algorithm = 1;
            quint64 digits = 1;
            quint64 type = 2;
            Reader inner{bytes};
            while (!inner.atEnd()) {
                int n = 0;
                quint64 v = 0;
                QByteArray b;
                bool isB = false;
                if (!inner.field(&n, &v, &b, &isB)) {
                    break;
                }
                switch (n) {
                case 1: secret = b; break;
                case 2: name = QString::fromUtf8(b); break;
                case 3: issuer = QString::fromUtf8(b); break;
                case 4: algorithm = v; break;
                case 5: digits = v; break;
                case 6: type = v; break;
                default: break;
                }
            }
            if (type == 1) { // counter based
                ++hotp;
                continue;
            }
            if (secret.isEmpty()) {
                continue;
            }
            // the name often reads "Issuer:account"
            if (issuer.isEmpty() && name.contains(QLatin1Char(':'))) {
                issuer = name.section(QLatin1Char(':'), 0, 0).trimmed();
                name = name.section(QLatin1Char(':'), 1).trimmed();
            } else if (name.startsWith(issuer + QLatin1Char(':')) && !issuer.isEmpty()) {
                name = name.mid(issuer.size() + 1).trimmed();
            }
            accounts << makeAccount(issuer, name, secret, int(algorithm), int(digits));
        }
        if (accounts.isEmpty()) {
            *error = hotp > 0 ? QObject::tr("These codes are counter based (HOTP), which KEEGO does not support.")
                              : QObject::tr("This Google Authenticator export holds no usable code.");
        }
        return accounts;
    }
} // namespace

QList<OtpQr::Account> OtpQr::parse(const QString& text, QString* error)
{
    // spaces in the label ("Facebook:Jean Dupont") are common and make QUrl reject the whole link
    QString trimmed = text.trimmed();
    trimmed.replace(QLatin1Char(' '), QStringLiteral("%20"));
    const QUrl url(trimmed);

    if (trimmed.startsWith(QLatin1String("otpauth-migration://"), Qt::CaseInsensitive)) {
        return parseMigration(url, error);
    }

    if (!trimmed.startsWith(QLatin1String("otpauth://"), Qt::CaseInsensitive)) {
        // say what the code is, never its content: a web address shows its site only, anything else its size
        QString what;
        if (url.isValid() && !url.scheme().isEmpty() && url.scheme().size() < 12 && !url.host().isEmpty()) {
            what = QObject::tr("a link to %1 (%2)").arg(url.host(), url.scheme());
        } else if (url.isValid() && !url.scheme().isEmpty() && url.scheme().size() < 12) {
            what = QObject::tr("a %1: code").arg(url.scheme());
        } else {
            what = QObject::tr("text of %1 characters").arg(text.trimmed().size());
        }
        *error = QObject::tr("This QR code is not a one-time code: it holds %1, not an otpauth:// link.").arg(what);
        return {};
    }
    if (!url.isValid()) {
        *error = QObject::tr("This one-time code link is damaged and cannot be read.");
        return {};
    }
    if (url.host().compare(QLatin1String("totp"), Qt::CaseInsensitive) != 0) {
        *error = url.host().compare(QLatin1String("hotp"), Qt::CaseInsensitive) == 0
                     ? QObject::tr("This code is counter based (HOTP), which KEEGO does not support.")
                     : QObject::tr("This one-time code type is not supported.");
        return {};
    }
    const auto settings = Totp::parseSettings(trimmed);
    const QString problem = settings ? Totp::checkValidSettings(settings) : QObject::tr("not recognized");
    if (!problem.isEmpty()) {
        *error = QObject::tr("One-time code: %1").arg(problem);
        return {};
    }

    // label: "Issuer:account" or "account"; the issuer parameter wins
    QString label = QUrl::fromPercentEncoding(url.path().mid(1).toUtf8());
    QString issuer = QUrlQuery(url).queryItemValue(QStringLiteral("issuer"), QUrl::FullyDecoded);
    QString account = label;
    if (label.contains(QLatin1Char(':'))) {
        const QString prefix = label.section(QLatin1Char(':'), 0, 0).trimmed();
        account = label.section(QLatin1Char(':'), 1).trimmed();
        if (issuer.isEmpty()) {
            issuer = prefix;
        }
    }
    Account out;
    out.uri = trimmed;
    out.issuer = issuer.trimmed();
    out.account = account.trimmed();
    return {out};
}
