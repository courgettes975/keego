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
#include <QTest>

#include "config-keepassx-tests.h"
#include "core/CertificateInfo.h"
#include "core/CertificateVault.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/EntryAttributes.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "crypto/Crypto.h"

namespace
{
    // SHA-256 of tests/data/certs/test-valid.* (printed by make-fixtures.ps1)
    const QString ValidSha256 =
        QStringLiteral("73:C6:15:04:09:A3:25:12:5B:90:6A:8A:FB:B7:B6:73:BC:8B:EA:4C:9F:2A:F8:82:77:B7:90:D5:6B:D5:CC:3C");

    QByteArray file(const QString& name)
    {
        QFile f(QString("%1/certs/%2").arg(KEEPASSX_TEST_DATA_DIR, name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
} // namespace

class TestCertificateVault : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testPemCertificate();
    void testPemWithPrivateKeyIsDetected();
    void testDer();
    void testPkcs12();
    void testPkcs12WrongPassword();
    void testPkcs12EmptyPassword();
    void testExpired();
    void testDaysLeftArithmetic();
    void testGarbageRejected();
    void testSupportedNames();
    void testImportCreatesEntry();
    void testImportPkcs12KeepsPasswordWithEntry();
    void testDuplicateRefused();
    void testExpiring();
    void testNonVaultEntriesIgnored();
    void testPemBundle();
    void testPemWithLeadingText();
    void testPkcs7Der();
    void testPkcs7Pem();
    void testPkcs7Garbage();
    void testImportIgnoresExtension();
    void testImportBundleOneEntryPerCertificate();
    void testImportBundleSkipsDuplicates();
    void testImportBundleKeepsKeyFileWhole();
    void testRemoveToRecycleBin();
    void testRemovePermanent();
    void testRemoveRefusesOtherEntries();
    void testExportPemAndDer();
    void testExportNeverWritesKey();
    void testDerTrailingBytesNotExported();
    void testExportOriginal();
    void testExportPkcs12CertificateOnly();
    void testExportErrors();
    void testNameAndDescription();
};

QTEST_GUILESS_MAIN(TestCertificateVault)

void TestCertificateVault::initTestCase()
{
    QVERIFY(Crypto::init());
    QVERIFY2(!file("test-valid.pem").isEmpty(), "test fixtures missing");
}

void TestCertificateVault::testPemCertificate()
{
    QString error;
    const auto list = CertificateParser::parse(file("test-valid.pem"), {}, &error);
    QCOMPARE(list.size(), 1);
    const auto& c = list[0];
    QCOMPARE(c.commonName, QString("KEEGO Test Valid"));
    QVERIFY(c.subject.contains("KEEGO Tests"));
    QVERIFY(c.isSelfSigned());
    QCOMPARE(c.sha256, ValidSha256);
    QCOMPARE(c.sha256Hex(), ValidSha256.toLower().remove(':')); // same value without colons
    QCOMPARE(c.sha256Hex().size(), 64);
    QCOMPARE(c.format, QString("PEM"));
    QVERIFY(!c.hasPrivateKey);
    QCOMPARE(c.notBefore.date(), QDate(2026, 1, 1));
    QCOMPARE(c.notAfter.date(), QDate(2046, 1, 1));
    QVERIFY(!c.isExpired());
    QVERIFY(!c.serialNumber.isEmpty());
}

void TestCertificateVault::testPemWithPrivateKeyIsDetected()
{
    const auto list = CertificateParser::parse(file("test-withkey.pem"), {}, nullptr);
    QCOMPARE(list.size(), 1);
    QVERIFY(list[0].hasPrivateKey);
    QCOMPARE(list[0].sha256, ValidSha256);
}

void TestCertificateVault::testDer()
{
    const auto list = CertificateParser::parse(file("test-valid.crt"), {}, nullptr);
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].format, QString("DER"));
    QCOMPARE(list[0].sha256, ValidSha256);
}

void TestCertificateVault::testPkcs12()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#12 is read through the Windows crypto API");
#endif
    QString error;
    const auto list = CertificateParser::parse(file("test-valid.pfx"), "keego-test", &error);
    QVERIFY2(list.size() == 1, qPrintable(error));
    QCOMPARE(list[0].sha256, ValidSha256);
    QCOMPARE(list[0].format, QString("PKCS#12"));
    QVERIFY(list[0].hasPrivateKey);
}

void TestCertificateVault::testPkcs12WrongPassword()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#12 is read through the Windows crypto API");
#endif
    QString error;
    QVERIFY(CertificateParser::parse(file("test-valid.pfx"), "wrong", &error).isEmpty());
    QVERIFY(!error.isEmpty());
    QVERIFY(!error.contains("wrong")); // the password is never echoed
}

void TestCertificateVault::testPkcs12EmptyPassword()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#12 is read through the Windows crypto API");
#endif
    QString error;
    const auto list = CertificateParser::parse(file("test-nopass.pfx"), {}, &error);
    QVERIFY2(list.size() == 1, qPrintable(error));
    QCOMPARE(list[0].commonName, QString("KEEGO Test NoPassword"));
}

void TestCertificateVault::testExpired()
{
    const auto list = CertificateParser::parse(file("test-expired.pem"), {}, nullptr);
    QCOMPARE(list.size(), 1);
    QVERIFY(list[0].isExpired());
    QVERIFY(list[0].daysLeft() < 0);
}

void TestCertificateVault::testDaysLeftArithmetic()
{
    const QDateTime now = QDateTime(QDate(2026, 6, 1), QTime(12, 0), Qt::UTC);
    CertificateInfo c;
    c.notAfter = now.addSecs(36 * 3600);
    QCOMPARE(c.daysLeft(now), 1);
    c.notAfter = now.addSecs(12 * 3600);
    QCOMPARE(c.daysLeft(now), 0);
    QVERIFY(!c.isExpired(now));
    c.notAfter = now.addSecs(-3600);
    QCOMPARE(c.daysLeft(now), -1);
    QVERIFY(c.isExpired(now));
    c.notAfter = now.addDays(30);
    QCOMPARE(c.daysLeft(now), 30);
}

void TestCertificateVault::testGarbageRejected()
{
    QString error;
    QVERIFY(CertificateParser::parse("this is not a certificate", {}, &error).isEmpty());
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(CertificateParser::parse("-----BEGIN PRIVATE KEY-----\nAAAA\n-----END PRIVATE KEY-----\n", {}, &error)
                .isEmpty());
    QVERIFY(!error.isEmpty());
    QVERIFY(CertificateParser::parse({}, {}, &error).isEmpty());
    QVERIFY(CertificateParser::parse(QByteArray(CertificateParser::MaxFileSize + 1, 'x'), {}, &error).isEmpty());
}

void TestCertificateVault::testSupportedNames()
{
    for (const char* n : {"a.p12", "a.PFX", "a.pem", "a.cer", "a.crt", "a.der", "a.cert", "a.p7b", "a.P7C"}) {
        QVERIFY(CertificateParser::isSupportedFileName(n));
    }
    for (const char* n : {"a.txt", "a", "a.key", "a.kdbx"}) {
        QVERIFY(!CertificateParser::isSupportedFileName(n));
    }
}

void TestCertificateVault::testImportCreatesEntry()
{
    Database db;
    QString error;
    auto* entry = CertificateVault::importData(&db, nullptr, "test-withkey.pem", file("test-withkey.pem"), {}, &error);
    QVERIFY2(entry, qPrintable(error));

    QCOMPARE(entry->title(), QString("KEEGO Test Valid"));
    QCOMPARE(entry->group()->name(), QString("Certificates"));
    QVERIFY(!entry->uuid().isNull());
    QVERIFY(!entry->group()->uuid().isNull());
    QVERIFY(entry->attachments()->hasKey("test-withkey.pem"));
    QCOMPARE(entry->attachments()->value("test-withkey.pem"), file("test-withkey.pem"));
    QVERIFY(entry->timeInfo().expires());
    QCOMPARE(entry->timeInfo().expiryTime().date(), QDate(2046, 1, 1));
    QVERIFY(CertificateVault::isVaultEntry(entry));

    // no key material in attributes, the PEM file has no password
    for (const auto& key : entry->attributes()->keys()) {
        QVERIFY(!entry->attributes()->value(key).contains("PRIVATE KEY"));
    }
    QVERIFY(entry->password().isEmpty());

    const auto items = CertificateVault::items(&db);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].info.sha256, ValidSha256);
    QVERIFY(items[0].info.hasPrivateKey);
    QCOMPARE(items[0].info.notAfter.date(), QDate(2046, 1, 1));
}

void TestCertificateVault::testImportPkcs12KeepsPasswordWithEntry()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#12 is read through the Windows crypto API");
#endif
    Database db;
    QString error;
    auto* entry = CertificateVault::importData(&db, nullptr, "test-valid.pfx", file("test-valid.pfx"), "keego-test", &error);
    QVERIFY2(entry, qPrintable(error));
    QCOMPARE(entry->password(), QString("keego-test"));
    // the password appears only in the password field, never in the public attributes
    for (const auto& key : entry->attributes()->keys()) {
        if (key != "Password") {
            QVERIFY2(!entry->attributes()->value(key).contains("keego-test"), qPrintable(key));
        }
    }

    // wrong password: nothing is created
    Database db2;
    QVERIFY(!CertificateVault::importData(&db2, nullptr, "test-valid.pfx", file("test-valid.pfx"), "nope", &error));
    QVERIFY(CertificateVault::items(&db2).isEmpty());
    QVERIFY(db2.rootGroup()->entriesRecursive().isEmpty());
}

void TestCertificateVault::testDuplicateRefused()
{
    Database db;
    QString error;
    QVERIFY(CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, &error));
    // the same certificate in another format is the same certificate
    QVERIFY(!CertificateVault::importData(&db, nullptr, "b.crt", file("test-valid.crt"), {}, &error));
    QVERIFY(error.contains("already"));
    QCOMPARE(CertificateVault::items(&db).size(), 1);
}

void TestCertificateVault::testExpiring()
{
    Database db;
    QVERIFY(CertificateVault::importData(&db, nullptr, "x.pem", file("test-expired.pem"), {}, nullptr));
    QVERIFY(CertificateVault::importData(&db, nullptr, "y.pem", file("test-valid.pem"), {}, nullptr));

    // expired one is always reported, the valid one (2046) only far in the future
    auto soon = CertificateVault::expiring(&db, 30);
    QCOMPARE(soon.size(), 1);
    QCOMPARE(soon[0].info.commonName, QString("KEEGO Test Expired"));

    const QDateTime late = QDateTime(QDate(2045, 12, 20), QTime(0, 0), Qt::UTC);
    QCOMPARE(CertificateVault::expiring(&db, 30, late).size(), 2);
    QCOMPARE(CertificateVault::expiring(&db, 5, late).size(), 1);

    // sorted: soonest expiry first
    const auto all = CertificateVault::items(&db);
    QCOMPARE(all.first().info.commonName, QString("KEEGO Test Expired"));
}

void TestCertificateVault::testNonVaultEntriesIgnored()
{
    Database db;
    auto* e = new Entry();
    e->setGroup(db.rootGroup());
    e->setTitle("normal");
    e->attributes()->set("KEEGO.Certificate.SHA256", "AA:BB"); // forged detail without the marker
    QVERIFY(CertificateVault::items(&db).isEmpty());
    QVERIFY(!CertificateVault::isVaultEntry(e));
}

void TestCertificateVault::testPemBundle()
{
    const auto list = CertificateParser::parse(file("test-bundle.pem"), {}, nullptr);
    QCOMPARE(list.size(), 2);
    QCOMPARE(list[0].sha256, ValidSha256);
    QCOMPARE(list[1].commonName, QString("KEEGO Test Expired"));
    QVERIFY(!list[0].der.isEmpty());
}

void TestCertificateVault::testPemWithLeadingText()
{
    // openssl adds "Bag Attributes" or "-text" output before the block
    const QByteArray data = "Bag Attributes\n    friendlyName: test\nsubject=CN = x\n" + file("test-valid.pem");
    const auto list = CertificateParser::parse(data, {}, nullptr);
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].sha256, ValidSha256);
}

void TestCertificateVault::testPkcs7Der()
{
    QString error;
    const auto list = CertificateParser::parse(file("test-chain.p7b"), {}, &error);
    QVERIFY2(list.size() == 2, qPrintable(error));
    QCOMPARE(list[0].format, QString("PKCS#7"));
    QCOMPARE(list[0].sha256, ValidSha256);
    QCOMPARE(list[1].commonName, QString("KEEGO Test Expired"));
    QVERIFY(!list[0].hasPrivateKey);
}

void TestCertificateVault::testPkcs7Pem()
{
    const auto list = CertificateParser::parse(file("test-chain-pem.p7b"), {}, nullptr);
    QCOMPARE(list.size(), 2);
    QCOMPARE(list[0].sha256, ValidSha256);
}

void TestCertificateVault::testPkcs7Garbage()
{
    // a truncated .p7b must be refused cleanly, never crash
    QByteArray cut = file("test-chain.p7b");
    cut.truncate(cut.size() / 2);
    QVERIFY(CertificateParser::parse(cut, {}, nullptr).isEmpty());
    QVERIFY(CertificateParser::parse(QByteArray::fromHex("3003020100"), {}, nullptr).isEmpty());
    QVERIFY(CertificateParser::parse(QByteArray::fromHex("3084ffffffff"), {}, nullptr).isEmpty());
}

void TestCertificateVault::testImportIgnoresExtension()
{
    // the content decides: a PEM saved as .txt or with no extension is accepted
    Database db;
    QString error;
    QVERIFY2(CertificateVault::importData(&db, nullptr, "notes.txt", file("test-valid.pem"), {}, &error), qPrintable(error));
    QVERIFY(!CertificateVault::importData(&db, nullptr, "x.kdbx", "not a certificate", {}, &error));
}

void TestCertificateVault::testImportBundleOneEntryPerCertificate()
{
    Database db;
    const auto result = CertificateVault::importBundle(&db, nullptr, "chain.p7b", file("test-chain.p7b"), {});
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.imported, 2);
    QCOMPARE(result.duplicates, 0);
    QCOMPARE(CertificateVault::items(&db).size(), 2);
    // each entry carries its own single-certificate PEM, which parses back to that certificate
    for (auto* entry : result.entries) {
        QCOMPARE(entry->attachments()->keys().size(), 1);
        const auto parsed = CertificateParser::parse(entry->attachments()->value(entry->attachments()->keys().first()), {}, nullptr);
        QCOMPARE(parsed.size(), 1);
        QCOMPARE(parsed[0].sha256, entry->attributes()->value("KEEGO.Certificate.SHA256"));
    }
}

void TestCertificateVault::testImportBundleSkipsDuplicates()
{
    Database db;
    QVERIFY(CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr));
    const auto result = CertificateVault::importBundle(&db, nullptr, "chain.pem", file("test-bundle.pem"), {});
    QCOMPARE(result.imported, 1);
    QCOMPARE(result.duplicates, 1);
    QVERIFY(result.error.isEmpty());
    QCOMPARE(CertificateVault::items(&db).size(), 2);

    // importing the same single certificate again is a skip, not an error
    const auto again = CertificateVault::importBundle(&db, nullptr, "a.crt", file("test-valid.crt"), {});
    QCOMPARE(again.imported, 0);
    QCOMPARE(again.duplicates, 1);
    QVERIFY(again.error.isEmpty());

    const auto bad = CertificateVault::importBundle(&db, nullptr, "x.pem", "garbage", {});
    QVERIFY(!bad.error.isEmpty());
}

void TestCertificateVault::testImportBundleKeepsKeyFileWhole()
{
    Database db;
    const auto result = CertificateVault::importBundle(&db, nullptr, "k.pem", file("test-withkey.pem"), {});
    QCOMPARE(result.imported, 1);
    QCOMPARE(result.entries.first()->attachments()->value("k.pem"), file("test-withkey.pem"));
    QVERIFY(CertificateVault::items(&db).first().info.hasPrivateKey);
}

void TestCertificateVault::testRemoveToRecycleBin()
{
    Database db;
    db.metadata()->setRecycleBinEnabled(true);
    auto* entry = CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr);
    QVERIFY(entry);
    QVERIFY(!CertificateVault::deletesPermanently(&db));
    QVERIFY(CertificateVault::remove(&db, entry));
    QVERIFY(entry->isRecycled()); // still exists, in the recycle bin
    QVERIFY(CertificateVault::items(&db).isEmpty());
    QVERIFY(CertificateVault::expiring(&db, 100000).isEmpty());
    // a recycled certificate does not block a new import of the same file
    QVERIFY(CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr));
}

void TestCertificateVault::testRemovePermanent()
{
    Database db;
    db.metadata()->setRecycleBinEnabled(false);
    auto* entry = CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr);
    QVERIFY(entry);
    const QUuid uuid = entry->uuid();
    QVERIFY(CertificateVault::deletesPermanently(&db));
    QVERIFY(CertificateVault::remove(&db, entry));
    QVERIFY(!db.rootGroup()->findEntryByUuid(uuid));
    QVERIFY(CertificateVault::items(&db).isEmpty());
}

void TestCertificateVault::testRemoveRefusesOtherEntries()
{
    Database db;
    auto* normal = new Entry();
    normal->setGroup(db.rootGroup());
    QVERIFY(!CertificateVault::remove(&db, normal)); // not a vault entry: untouched
    QVERIFY(!normal->isRecycled());
    QVERIFY(!CertificateVault::remove(&db, nullptr));

    // an entry of another database is refused
    Database other;
    auto* foreign = CertificateVault::importData(&other, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr);
    QVERIFY(!CertificateVault::remove(&db, foreign));
    QCOMPARE(CertificateVault::items(&other).size(), 1);
}

void TestCertificateVault::testExportPemAndDer()
{
    Database db;
    auto* entry = CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr);
    QVERIFY(entry);
    QString error;
    // DER export is byte for byte the DER file of the same certificate
    QCOMPARE(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Der, &error), file("test-valid.crt"));
    const QByteArray pem = CertificateVault::exportData(entry, CertificateVault::ExportFormat::Pem, &error);
    QVERIFY(pem.startsWith("-----BEGIN CERTIFICATE-----"));
    const auto parsed = CertificateParser::parse(pem, {}, nullptr);
    QCOMPARE(parsed.size(), 1);
    QCOMPARE(parsed[0].sha256, ValidSha256);
}

void TestCertificateVault::testExportNeverWritesKey()
{
    Database db;
    auto* entry = CertificateVault::importData(&db, nullptr, "k.pem", file("test-withkey.pem"), {}, nullptr);
    QVERIFY(entry);
    QVERIFY(CertificateVault::storedFileHasPrivateKey(entry));
    const QByteArray pem = CertificateVault::exportData(entry, CertificateVault::ExportFormat::Pem, nullptr);
    QVERIFY(!pem.isEmpty());
    QVERIFY(!pem.contains("PRIVATE KEY"));
    QCOMPARE(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Der, nullptr), file("test-valid.crt"));
}

void TestCertificateVault::testDerTrailingBytesNotExported()
{
    // A raw DER file with data after the certificate (for example a concatenated key): the parsed certificate and
    // every "certificate only" export contain the certificate alone, never the trailing bytes
    const QByteArray cert = file("test-valid.crt");
    const QByteArray data = cert + QByteArray("KEEGO-TRAILING-MARKER-0123456789");
    const auto list = CertificateParser::parse(data, {}, nullptr);
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].der, cert);

    Database db;
    auto* entry = CertificateVault::importData(&db, nullptr, "a.der", data, {}, nullptr);
    QVERIFY(entry);
    QCOMPARE(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Der, nullptr), cert);
    const QByteArray pem = CertificateVault::exportData(entry, CertificateVault::ExportFormat::Pem, nullptr);
    QVERIFY(!pem.contains("KEEGO-TRAILING-MARKER"));
    const auto parsed = CertificateParser::parse(pem, {}, nullptr);
    QCOMPARE(parsed.size(), 1);
    QCOMPARE(parsed[0].der, cert);
}

void TestCertificateVault::testExportOriginal()
{
    Database db;
    auto* entry = CertificateVault::importData(&db, nullptr, "k.pem", file("test-withkey.pem"), {}, nullptr);
    QVERIFY(entry);
    QCOMPARE(CertificateVault::storedFileName(entry), QString("k.pem"));
    QCOMPARE(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Original, nullptr),
             file("test-withkey.pem"));
}

void TestCertificateVault::testExportPkcs12CertificateOnly()
{
#ifndef Q_OS_WIN
    QSKIP("PKCS#12 is read through the Windows crypto API");
#endif
    Database db;
    auto* entry =
        CertificateVault::importData(&db, nullptr, "v.pfx", file("test-valid.pfx"), "keego-test", nullptr);
    QVERIFY(entry);
    QString error;
    // the entry password opens the file; only the public certificate comes out
    const QByteArray der = CertificateVault::exportData(entry, CertificateVault::ExportFormat::Der, &error);
    QVERIFY2(!der.isEmpty(), qPrintable(error));
    QCOMPARE(der, file("test-valid.crt"));
    QCOMPARE(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Original, nullptr), file("test-valid.pfx"));
}

void TestCertificateVault::testExportErrors()
{
    Database db;
    QString error;
    auto* normal = new Entry();
    normal->setGroup(db.rootGroup());
    QVERIFY(CertificateVault::exportData(normal, CertificateVault::ExportFormat::Pem, &error).isEmpty());
    QVERIFY(!error.isEmpty());
    QVERIFY(CertificateVault::exportData(nullptr, CertificateVault::ExportFormat::Pem, &error).isEmpty());

    // attachment removed by hand
    auto* entry = CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr);
    entry->attachments()->remove("a.pem");
    error.clear();
    QVERIFY(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Pem, &error).isEmpty());
    QVERIFY(!error.isEmpty());

    // attachment replaced by another certificate: the entry's certificate is not there any more
    entry->attachments()->set("a.pem", file("test-expired.pem"));
    error.clear();
    QVERIFY(CertificateVault::exportData(entry, CertificateVault::ExportFormat::Der, &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestCertificateVault::testNameAndDescription()
{
    Database db;
    auto* entry = CertificateVault::importData(&db, nullptr, "a.pem", file("test-valid.pem"), {}, nullptr);
    QVERIFY(entry);
    QCOMPARE(CertificateVault::defaultName(entry), QString("KEEGO Test Valid"));
    QVERIFY(CertificateVault::items(&db).first().description.isEmpty());

    // own name and description (an ordinary title and notes: nothing added to the file format)
    QVERIFY(CertificateVault::setNameAndDescription(entry, "  VPN siege  ", "Certificat du VPN\nrenouveler en mars"));
    QCOMPARE(entry->title(), QString("VPN siege"));
    QCOMPARE(entry->notes(), QString("Certificat du VPN\nrenouveler en mars"));
    QCOMPARE(entry->historyItems().size(), 1);
    auto items = CertificateVault::items(&db);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].info.commonName, QString("VPN siege"));
    QCOMPARE(items[0].description, QString("Certificat du VPN\nrenouveler en mars"));
    // the certificate itself is untouched
    QCOMPARE(items[0].info.sha256, ValidSha256);
    QVERIFY(CertificateVault::isVaultEntry(entry));

    // same values again: no new history version
    QVERIFY(CertificateVault::setNameAndDescription(entry, "VPN siege", "Certificat du VPN\nrenouveler en mars\n"));
    QCOMPARE(entry->historyItems().size(), 1);

    // a name on several lines becomes one line; an empty name goes back to the certificate name
    QVERIFY(CertificateVault::setNameAndDescription(entry, "a\nb", {}));
    QCOMPARE(entry->title(), QString("a b"));
    QVERIFY(entry->notes().isEmpty());
    QVERIFY(CertificateVault::setNameAndDescription(entry, "   ", "x"));
    QCOMPARE(entry->title(), QString("KEEGO Test Valid"));

    // refused: an entry outside the vault, a null entry, a recycled entry
    auto* normal = new Entry();
    normal->setGroup(db.rootGroup());
    normal->setTitle("normal");
    QVERIFY(!CertificateVault::setNameAndDescription(normal, "x", "y"));
    QCOMPARE(normal->title(), QString("normal"));
    QVERIFY(!CertificateVault::setNameAndDescription(nullptr, "x", "y"));
    QVERIFY(CertificateVault::defaultName(normal).isEmpty());
    db.metadata()->setRecycleBinEnabled(true);
    QVERIFY(CertificateVault::remove(&db, entry));
    QVERIFY(!CertificateVault::setNameAndDescription(entry, "late", "late"));
    QCOMPARE(entry->title(), QString("KEEGO Test Valid"));
}

#include "TestCertificateVault.moc"
