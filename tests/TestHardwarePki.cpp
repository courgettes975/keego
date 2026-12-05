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

#include <QFile>
#include <QObject>
#include <QTemporaryDir>
#include <QTest>
#include <zlib.h>

#include "config-keepassx-tests.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/EntryAttributes.h"
#include "core/Group.h"
#include "core/HardwarePki.h"
#include "crypto/Crypto.h"

using namespace HardwarePki;

namespace
{
    QByteArray fixtureFile(const QString& name)
    {
        QFile f(QString("%1/certs/%2").arg(KEEPASSX_TEST_DATA_DIR, name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

    // DER of tests/data/certs/test-valid.crt (a DER file)
    QByteArray validDer()
    {
        return fixtureFile("test-valid.crt");
    }

    // DER of the first CERTIFICATE block of a PEM fixture
    QByteArray derFromPem(const QString& name)
    {
        const QByteArray pem = fixtureFile(name);
        const int begin = pem.indexOf("-----BEGIN CERTIFICATE-----");
        const int end = pem.indexOf("-----END CERTIFICATE-----");
        if (begin < 0 || end < 0) {
            return {};
        }
        QByteArray body = pem.mid(begin + 27, end - begin - 27);
        body.replace("\r", "").replace("\n", "");
        return QByteArray::fromBase64(body);
    }

    QByteArray tlv(int tag, const QByteArray& value)
    {
        QByteArray out;
        out.append(static_cast<char>(tag));
        const int n = value.size();
        if (n < 0x80) {
            out.append(static_cast<char>(n));
        } else if (n < 0x100) {
            out.append(char(0x81)).append(static_cast<char>(n));
        } else {
            out.append(char(0x82)).append(static_cast<char>(n >> 8)).append(static_cast<char>(n & 0xFF));
        }
        return out + value;
    }

    QByteArray pivObject(const QByteArray& certificate, char certInfo)
    {
        return tlv(0x53, tlv(0x70, certificate) + tlv(0x71, QByteArray(1, certInfo)) + tlv(0xFE, QByteArray()));
    }

    QByteArray gzipBytes(const QByteArray& input)
    {
        z_stream stream = {};
        deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY);
        QByteArray out(static_cast<int>(deflateBound(&stream, static_cast<uLong>(input.size()))) + 64, '\0');
        stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
        stream.avail_in = static_cast<uInt>(input.size());
        stream.next_out = reinterpret_cast<Bytef*>(out.data());
        stream.avail_out = static_cast<uInt>(out.size());
        deflate(&stream, Z_FINISH);
        out.resize(static_cast<int>(stream.total_out));
        deflateEnd(&stream);
        return out;
    }

    Certificate certificateOf(const QByteArray& der, const QString& source = QStringLiteral("PIV 9A"))
    {
        Certificate certificate;
        QString error;
        if (!certificateFromDer(der, &certificate, &error)) {
            qWarning() << error;
        }
        certificate.source = source;
        certificate.keyId = QStringLiteral("9A");
        certificate.info.format = QStringLiteral("PIV");
        return certificate;
    }

    Token tokenOf()
    {
        Token token;
        token.kind = QStringLiteral("PIV");
        token.location = QStringLiteral("Reader 0");
        token.label = QStringLiteral("Reader 0");
        return token;
    }
} // namespace

class TestHardwarePki : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testPivSlots();
    void testPivGetDataApdu();
    void testParsePivObject();
    void testParsePivObjectGzip();
    void testParsePivObjectRejectsBadData();
    void testCertificateFromDer();
    void testPkcs11String();
    void testMockModule();
    void testMockModuleIncomplete();
    void testNotAModule();
    void testSignatureOfUnsignedFile();
    void testAssociateNewEntry();
    void testAssociateExistingEntry();
    void testAssociateReplace();
    void testNoSecretIsStored();
    void testLiveScansAreConsistent();
};

QTEST_GUILESS_MAIN(TestHardwarePki)

void TestHardwarePki::initTestCase()
{
    QVERIFY(Crypto::init());
    QVERIFY2(!validDer().isEmpty(), "test fixtures missing");
    QVERIFY2(!derFromPem("test-expired.pem").isEmpty(), "test fixtures missing");
}

void TestHardwarePki::testPivSlots()
{
    QCOMPARE(pivSlots().size(), 4 + 20);
    QCOMPARE(pivObjectId("9A"), quint32(0x5FC105));
    QCOMPARE(pivObjectId("9c"), quint32(0x5FC10A));
    QCOMPARE(pivObjectId("9D"), quint32(0x5FC10B));
    QCOMPARE(pivObjectId("9E"), quint32(0x5FC101));
    QCOMPARE(pivObjectId("82"), quint32(0x5FC10D));
    QCOMPARE(pivObjectId("95"), quint32(0x5FC120));
    QCOMPARE(pivObjectId("81"), quint32(0));
    QCOMPARE(pivObjectId("96"), quint32(0));
    QCOMPARE(pivObjectId("ZZ"), quint32(0));
    for (const QString& slot : pivSlots()) {
        QVERIFY2(pivObjectId(slot) != 0, qPrintable(slot));
        QVERIFY2(!pivSlotName(slot).isEmpty(), qPrintable(slot));
    }
    QVERIFY(pivSlotName("00").isEmpty());
}

void TestHardwarePki::testPivGetDataApdu()
{
    QCOMPARE(pivGetDataApdu(0x5FC105).toHex(), QByteArray("00cb3fff055c035fc10500"));
    QCOMPARE(pivGetDataApdu(0x5FC10A).toHex(), QByteArray("00cb3fff055c035fc10a00"));
}

void TestHardwarePki::testParsePivObject()
{
    const QByteArray der = validDer();
    QVERIFY(der.size() > 0x100); // exercises the two-byte BER length
    QByteArray out;
    QString error;
    QVERIFY2(parsePivCertificateObject(pivObject(der, 0x00), &out, &error), qPrintable(error));
    QCOMPARE(out, der);
}

void TestHardwarePki::testParsePivObjectGzip()
{
    const QByteArray der = validDer();
    QByteArray out;
    QString error;
    QVERIFY2(parsePivCertificateObject(pivObject(gzipBytes(der), 0x01), &out, &error), qPrintable(error));
    QCOMPARE(out, der);

    // flagged as compressed but not gzip
    QVERIFY(!parsePivCertificateObject(pivObject(QByteArray("not gzip at all"), 0x01), &out, &error));
    QVERIFY(!error.isEmpty());
}

void TestHardwarePki::testParsePivObjectRejectsBadData()
{
    QByteArray out;
    QString error;
    QVERIFY(!parsePivCertificateObject(QByteArray(), &out, &error));
    QVERIFY(!parsePivCertificateObject(QByteArray::fromHex("7003010203"), &out, &error)); // wrong outer tag
    QVERIFY(!parsePivCertificateObject(tlv(0x53, QByteArray()), &out, &error));            // no certificate
    QVERIFY(!parsePivCertificateObject(tlv(0x53, tlv(0x70, QByteArray())), &out, &error)); // empty certificate

    QByteArray truncated = pivObject(validDer(), 0x00);
    truncated.chop(40);
    QVERIFY(!parsePivCertificateObject(truncated, &out, &error));

    // a well formed object whose content is not a certificate: the object parser accepts it, the DER parser does not
    QVERIFY(parsePivCertificateObject(pivObject(QByteArray("hello"), 0x00), &out, &error));
    Certificate certificate;
    QVERIFY(!certificateFromDer(out, &certificate, &error));
}

void TestHardwarePki::testCertificateFromDer()
{
    Certificate certificate;
    QString error;
    QVERIFY2(certificateFromDer(validDer(), &certificate, &error), qPrintable(error));
    QVERIFY(certificate.info.isValid());
    QCOMPARE(certificate.info.commonName, QStringLiteral("KEEGO Test Valid"));
    QCOMPARE(certificate.der, validDer());

    QVERIFY(!certificateFromDer(QByteArray("garbage"), &certificate, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!certificateFromDer(QByteArray(), &certificate, &error));
}

void TestHardwarePki::testPkcs11String()
{
    QCOMPARE(pkcs11String("Label           ", 16), QStringLiteral("Label"));
    QCOMPARE(pkcs11String("      ", 6), QString());
    const char withNul[] = {'A', 'B', '\0', ' ', ' '};
    QCOMPARE(pkcs11String(withNul, 5), QStringLiteral("AB"));
    QCOMPARE(pkcs11String("Caf\xC3\xA9  ", 7), QString::fromUtf8("Caf\xC3\xA9"));
}

void TestHardwarePki::testMockModule()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#11 inventory is only implemented on Windows");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile certFile(dir.filePath("mock.cer"));
    QVERIFY(certFile.open(QIODevice::WriteOnly));
    certFile.write(validDer());
    certFile.close();
    qputenv("KEEGO_MOCK_P11_CERT", certFile.fileName().toLocal8Bit());
    qunsetenv("KEEGO_MOCK_P11_MODE");

    const auto result = scanPkcs11(QString::fromUtf8(KEEGO_MOCK_P11_PATH));
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.module.manufacturer, QStringLiteral("KEEGO tests"));
    QCOMPARE(result.module.description, QStringLiteral("Mock PKCS#11 module"));
    QCOMPARE(result.module.cryptokiVersion, QStringLiteral("2.40"));
    QCOMPARE(result.module.libraryVersion, QStringLiteral("1.2"));
    QCOMPARE(result.module.signature, QStringLiteral("unsigned"));

    QCOMPARE(result.tokens.size(), 2);
    const Token& first = result.tokens[0];
    QCOMPARE(first.kind, QStringLiteral("PKCS#11"));
    QCOMPARE(first.label, QStringLiteral("KEEGO Test Token"));
    QCOMPARE(first.manufacturer, QStringLiteral("KEEGO tests"));
    QCOMPARE(first.model, QStringLiteral("Mock"));
    QCOMPARE(first.serial, QStringLiteral("0001"));
    QVERIFY(first.location.contains(QStringLiteral("Mock reader A")));
    QVERIFY(first.flags.contains(QStringLiteral("PIN: few tries left")));
    QVERIFY(first.flags.contains(QStringLiteral("login required for private objects")));
    QVERIFY(first.modulePath.endsWith(QStringLiteral(".dll")));

    // the public certificate is listed, the private one is not (and is reported in the log)
    QCOMPARE(first.certificates.size(), 1);
    const Certificate& certificate = first.certificates[0];
    QCOMPARE(certificate.label, QStringLiteral("Test certificate"));
    QCOMPARE(certificate.keyId, QStringLiteral("0102"));
    QCOMPARE(certificate.source, QStringLiteral("PKCS#11"));
    QCOMPARE(certificate.info.format, QStringLiteral("PKCS#11"));
    QCOMPARE(certificate.info.commonName, QStringLiteral("KEEGO Test Valid"));
    QCOMPARE(certificate.der, validDer());
    QVERIFY(result.log.join('\n').contains(QStringLiteral("cannot be read")));

    const Token& second = result.tokens[1];
    QCOMPARE(second.label, QStringLiteral("Empty Token"));
    QVERIFY(second.certificates.isEmpty());
    QVERIFY(!second.note.isEmpty());

    // scanning twice works (the module is initialised and finalised each time)
    const auto again = scanPkcs11(QString::fromUtf8(KEEGO_MOCK_P11_PATH));
    QVERIFY(again.error.isEmpty());
    QCOMPARE(again.tokens.size(), 2);
    qunsetenv("KEEGO_MOCK_P11_CERT");
}

void TestHardwarePki::testMockModuleIncomplete()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#11 inventory is only implemented on Windows");
#endif
    qputenv("KEEGO_MOCK_P11_MODE", "incomplete");
    const auto result = scanPkcs11(QString::fromUtf8(KEEGO_MOCK_P11_PATH));
    qunsetenv("KEEGO_MOCK_P11_MODE");
    QVERIFY(!result.error.isEmpty());
    QVERIFY(result.tokens.isEmpty());
}

void TestHardwarePki::testNotAModule()
{
    QVERIFY(!scanPkcs11(QStringLiteral("C:/this/file/does/not/exist.dll")).error.isEmpty());

    QTemporaryDir dir;
    QFile fake(dir.filePath("fake.dll"));
    QVERIFY(fake.open(QIODevice::WriteOnly));
    fake.write("this is not a library");
    fake.close();
    const auto result = scanPkcs11(fake.fileName());
    QVERIFY(!result.error.isEmpty());
    QVERIFY(result.tokens.isEmpty());

    // a real DLL that is not a PKCS#11 module: the C runtime of the system
    const QString kernel = qEnvironmentVariable("SystemRoot") + QStringLiteral("/System32/version.dll");
    if (QFile::exists(kernel)) {
        const auto notP11 = scanPkcs11(kernel);
        QVERIFY(!notP11.error.isEmpty());
        QVERIFY(notP11.tokens.isEmpty());
    }
}

void TestHardwarePki::testSignatureOfUnsignedFile()
{
#ifndef Q_OS_WIN
    QSKIP("Authenticode signatures are only checked on Windows");
#endif
    QTemporaryDir dir;
    QFile file(dir.filePath("plain.dll"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("text");
    file.close();
    const QString state = signatureState(file.fileName());
    QVERIFY2(state == QLatin1String("unsigned") || state == QLatin1String("untrusted"), qPrintable(state));
    QVERIFY(!signatureText(state).isEmpty());
    QVERIFY(!signatureText("unknown").isEmpty());
}

void TestHardwarePki::testAssociateNewEntry()
{
    Database db;
    const Certificate certificate = certificateOf(validDer());
    QString error;
    Entry* entry = associate(&db, nullptr, tokenOf(), certificate, false, &error);
    QVERIFY2(entry, qPrintable(error));

    QCOMPARE(entry->group()->name(), QStringLiteral("Hardware certificates"));
    QCOMPARE(entry->title(), QStringLiteral("KEEGO Test Valid"));
    QVERIFY(isAssociated(entry));
    QCOMPARE(entry->attributes()->value(attribute("SHA256")), certificate.info.sha256);
    QCOMPARE(entry->attributes()->value(attribute("Kind")), QStringLiteral("PIV"));
    QCOMPARE(entry->attributes()->value(attribute("KeyId")), QStringLiteral("9A"));
    QCOMPARE(entry->attributes()->value(attribute("Location")), QStringLiteral("Reader 0"));
    QVERIFY(entry->timeInfo().expires());
    QCOMPARE(entry->timeInfo().expiryTime().toUTC(), certificate.info.notAfter);
    QCOMPARE(entry->attachments()->keys().size(), 1);
    QCOMPARE(entry->attachments()->values().size(), 1);
    QCOMPARE(*entry->attachments()->values().begin(), validDer()); // the public certificate

    // the same certificate cannot create a second entry
    QVERIFY(!associate(&db, nullptr, tokenOf(), certificate, false, &error));
    QVERIFY(!error.isEmpty());

    const auto list = associations(&db);
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].entry, entry);
    QCOMPARE(list[0].info.sha256, certificate.info.sha256);
    QCOMPARE(list[0].info.notAfter, certificate.info.notAfter);
    QCOMPARE(list[0].tokenLabel, QStringLiteral("Reader 0"));
}

void TestHardwarePki::testAssociateExistingEntry()
{
    Database db;
    auto* entry = new Entry();
    entry->setGroup(db.rootGroup());
    entry->setTitle(QStringLiteral("VPN"));
    entry->setPassword(QStringLiteral("keep-this"));
    const QDateTime expiry = QDateTime(QDate(2099, 1, 1), QTime(0, 0), Qt::UTC);
    entry->setExpires(true);
    entry->setExpiryTime(expiry);
    const int historyBefore = entry->historyItems().size();

    const Certificate certificate = certificateOf(validDer());
    QString error;
    QCOMPARE(associate(&db, entry, tokenOf(), certificate, false, &error), entry);
    QVERIFY(isAssociated(entry));
    QCOMPARE(entry->title(), QStringLiteral("VPN"));
    QCOMPARE(entry->password(), QStringLiteral("keep-this"));
    QCOMPARE(entry->timeInfo().expiryTime().toUTC(), expiry); // the user's own expiry is kept
    QVERIFY(entry->historyItems().size() > historyBefore);     // the previous state is in the history
    QCOMPARE(entry->group(), db.rootGroup());

    // associating again with the same certificate changes nothing
    const int historyAfter = entry->historyItems().size();
    QCOMPARE(associate(&db, entry, tokenOf(), certificate, false, &error), entry);
    QCOMPARE(entry->historyItems().size(), historyAfter);
}

void TestHardwarePki::testAssociateReplace()
{
    Database db;
    const Certificate first = certificateOf(validDer());
    const Certificate second = certificateOf(derFromPem("test-expired.pem"));
    QVERIFY(second.info.isValid());
    QVERIFY(first.info.sha256 != second.info.sha256);

    QString error;
    Entry* entry = associate(&db, nullptr, tokenOf(), first, false, &error);
    QVERIFY(entry);

    QVERIFY(!associate(&db, entry, tokenOf(), second, false, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(entry->attributes()->value(attribute("SHA256")), first.info.sha256); // unchanged

    QCOMPARE(associate(&db, entry, tokenOf(), second, true, &error), entry);
    QCOMPARE(entry->attributes()->value(attribute("SHA256")), second.info.sha256);

    QVERIFY(!associate(nullptr, nullptr, tokenOf(), first, false, &error));
    Certificate empty;
    QVERIFY(!associate(&db, nullptr, tokenOf(), empty, false, &error));
}

void TestHardwarePki::testNoSecretIsStored()
{
    Database db;
    Token token = tokenOf();
    token.modulePath = QStringLiteral("C:/modules/p11.dll");
    token.serial = QStringLiteral("0001");
    QString error;
    Entry* entry = associate(&db, nullptr, token, certificateOf(validDer()), false, &error);
    QVERIFY(entry);

    QVERIFY(entry->password().isEmpty());
    for (const QString& key : entry->attributes()->keys()) {
        QVERIFY2(!key.contains(QLatin1String("PIN"), Qt::CaseInsensitive), qPrintable(key));
        if (EntryAttributes::isDefaultAttribute(key)) {
            continue;
        }
        QVERIFY2(key.startsWith(QLatin1String("KEEGO.PKI")), qPrintable(key));
    }
}

void TestHardwarePki::testLiveScansAreConsistent()
{
    // Whatever hardware is (or is not) connected, the scan must not crash and its result must be coherent.
    const auto piv = scanPiv();
    for (const auto& token : piv.tokens) {
        QCOMPARE(token.kind, QStringLiteral("PIV"));
        QVERIFY(!token.location.isEmpty());
        if (token.certificates.isEmpty()) {
            QVERIFY2(!token.note.isEmpty(), qPrintable(token.location));
        }
        for (const auto& certificate : token.certificates) {
            QVERIFY(certificate.info.isValid());
            QVERIFY(certificate.source.startsWith(QLatin1String("PIV ")));
            QVERIFY(!certificate.der.isEmpty());
        }
    }
    for (const QString& path : candidateModules()) {
        QVERIFY(QFile::exists(path));
    }
}

#include "TestHardwarePki.moc"
