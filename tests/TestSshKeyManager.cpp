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
#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/Group.h"
#include "crypto/Crypto.h"
#include "sshagent/KeeAgentSettings.h"
#include "sshagent/OpenSSHKey.h"
#include "sshagent/SshKeyManager.h"

class TestSshKeyManager : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testGenerateEd25519();
    void testGenerateRsaAndEcdsa();
    void testInvalidSizeRejected();
    void testExpiry();
    void testImportRoundTrip();
    void testImportRejectsGarbageAndDuplicates();
    void testEncryptedKeyIsListedWithoutInfo();
    void testAttachmentWithoutAgentSettingsIsFound();
    void testPlainEntriesIgnored();
    void testRecycledKeysIgnored();
    void testBitSizes();
};

QTEST_GUILESS_MAIN(TestSshKeyManager)

void TestSshKeyManager::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestSshKeyManager::testGenerateEd25519()
{
    Database db;
    QString error;
    auto* entry = SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Ed25519, 256, "alice@laptop", 0, &error);
    QVERIFY2(entry, qPrintable(error));

    QCOMPARE(entry->title(), QString("alice@laptop"));
    QCOMPARE(entry->group()->name(), QString("SSH keys"));
    QVERIFY(entry->attachments()->hasKey("id_ed25519"));
    QVERIFY(entry->attachments()->hasKey("id_ed25519.pub"));
    QVERIFY(entry->attachments()->value("id_ed25519").contains("BEGIN OPENSSH PRIVATE KEY"));
    QVERIFY(!entry->timeInfo().expires());

    // configured for the existing agent features
    KeeAgentSettings settings;
    QVERIFY(settings.fromEntry(entry));
    QVERIFY(settings.keyConfigured());
    QCOMPARE(settings.selectedType(), QString("attachment"));
    QCOMPARE(settings.attachmentName(), QString("id_ed25519"));

    const auto keys = SshKeyManager::list(&db);
    QCOMPARE(keys.size(), 1);
    const auto& k = keys[0];
    QVERIFY(k.infoAvailable);
    QVERIFY(k.agentConfigured);
    QVERIFY(!k.encrypted);
    QCOMPARE(k.type, QString("ssh-ed25519"));
    QVERIFY(k.sha256.startsWith("SHA256:"));
    QVERIFY(k.md5.startsWith("MD5:"));
    QCOMPARE(k.comment, QString("alice@laptop"));
    QVERIFY(k.publicKey.startsWith("ssh-ed25519 AAAA"));
    QVERIFY(k.publicKey.endsWith(" alice@laptop"));
    QCOMPARE(entry->notes(), k.publicKey);

    // the .pub attachment and publicKeyFile() are the public line only
    QCOMPARE(entry->attachments()->value("id_ed25519.pub"), SshKeyManager::publicKeyFile(k));
    QVERIFY(!SshKeyManager::publicKeyFile(k).contains("PRIVATE"));
}

void TestSshKeyManager::testGenerateRsaAndEcdsa()
{
    Database db;
    QString error;
    auto* rsa = SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Rsa, 2048, "rsa-key", 0, &error);
    QVERIFY2(rsa, qPrintable(error));
    auto* ec = SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Ecdsa, 384, "ec-key", 0, &error);
    QVERIFY2(ec, qPrintable(error));
    QVERIFY(rsa->attachments()->hasKey("id_rsa"));
    QVERIFY(ec->attachments()->hasKey("id_ecdsa"));

    const auto keys = SshKeyManager::list(&db);
    QCOMPARE(keys.size(), 2);
    QStringList types;
    for (const auto& k : keys) {
        QVERIFY(k.infoAvailable);
        types << k.type;
    }
    types.sort();
    QCOMPARE(types, QStringList({"ecdsa-sha2-nistp384", "ssh-rsa"}));
    // distinct keys have distinct fingerprints
    QVERIFY(keys[0].sha256 != keys[1].sha256);
}

void TestSshKeyManager::testInvalidSizeRejected()
{
    Database db;
    QString error;
    QVERIFY(!SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Rsa, 512, "weak", 0, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Ecdsa, 100, "x", 0, &error));
    QVERIFY(db.rootGroup()->entriesRecursive().isEmpty()); // nothing is created on failure
}

void TestSshKeyManager::testExpiry()
{
    Database db;
    auto* entry = SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Ed25519, 256, "exp", 90, nullptr);
    QVERIFY(entry);
    QVERIFY(entry->timeInfo().expires());
    const qint64 days = QDateTime::currentDateTimeUtc().daysTo(entry->timeInfo().expiryTime());
    QVERIFY2(days >= 89 && days <= 90, qPrintable(QString::number(days)));
}

void TestSshKeyManager::testImportRoundTrip()
{
    Database src;
    auto* generated = SshKeyManager::generate(&src, nullptr, SshKeyManager::KeyType::Ed25519, 256, "roundtrip", 0, nullptr);
    QVERIFY(generated);
    const auto original = SshKeyManager::list(&src).first();
    const QByteArray privateFile = generated->attachments()->value("id_ed25519");

    Database dst;
    QString error;
    auto* imported = SshKeyManager::importKey(&dst, nullptr, "id_ed25519", privateFile, QString(), 30, &error);
    QVERIFY2(imported, qPrintable(error));
    QCOMPARE(imported->attachments()->value("id_ed25519"), privateFile); // stored unchanged
    QVERIFY(imported->timeInfo().expires());
    const auto keys = SshKeyManager::list(&dst);
    QCOMPARE(keys.size(), 1);
    QCOMPARE(keys[0].sha256, original.sha256);
    QCOMPARE(keys[0].publicKey, original.publicKey);
}

void TestSshKeyManager::testImportRejectsGarbageAndDuplicates()
{
    Database db;
    QString error;
    QVERIFY(!SshKeyManager::importKey(&db, nullptr, "x", "not a key", QString(), 0, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!SshKeyManager::importKey(&db, nullptr, "x", {}, QString(), 0, &error));
    QVERIFY(!SshKeyManager::importKey(&db, nullptr, "x", QByteArray(SshKeyManager::MaxKeyFileSize + 1, 'x'), QString(), 0, &error));
    QVERIFY(db.rootGroup()->entriesRecursive().isEmpty());

    auto* generated = SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Ed25519, 256, "dup", 0, nullptr);
    QVERIFY(generated);
    const QByteArray privateFile = generated->attachments()->value("id_ed25519");
    QVERIFY(!SshKeyManager::importKey(&db, nullptr, "copy", privateFile, QString(), 0, &error));
    QVERIFY(error.contains("already"));
    QCOMPARE(SshKeyManager::list(&db).size(), 1);
}

void TestSshKeyManager::testEncryptedKeyIsListedWithoutInfo()
{
    QFile f(QString("%1/id_rsa-encrypted-asn1").arg(KEEPASSX_TEST_DATA_DIR));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray data = f.readAll();

    Database db;
    QString error;
    auto* entry = SshKeyManager::importKey(&db, nullptr, "id_rsa", data, "protected", 0, &error);
    QVERIFY2(entry, qPrintable(error));
    const auto keys = SshKeyManager::list(&db);
    QCOMPARE(keys.size(), 1);
    QVERIFY(keys[0].encrypted);
    QVERIFY(!keys[0].infoAvailable); // legacy encrypted PEM: no public part without the passphrase
    QVERIFY(keys[0].sha256.isEmpty()); // never shows the "(encrypted)" placeholder as a fingerprint
    QCOMPARE(entry->attachments()->value("id_rsa"), data); // stored unchanged, still encrypted
}

void TestSshKeyManager::testAttachmentWithoutAgentSettingsIsFound()
{
    Database src;
    auto* gen = SshKeyManager::generate(&src, nullptr, SshKeyManager::KeyType::Ed25519, 256, "plain", 0, nullptr);
    QVERIFY(gen);
    const auto original = SshKeyManager::list(&src).first();

    Database db;
    auto* e = new Entry();
    e->setGroup(db.rootGroup());
    e->setTitle("server");
    e->attachments()->set("my-key", gen->attachments()->value("id_ed25519"));
    e->attachments()->set("notes.txt", "hello");

    const auto keys = SshKeyManager::list(&db);
    QCOMPARE(keys.size(), 1);
    QVERIFY(!keys[0].agentConfigured);
    QCOMPARE(keys[0].attachmentName, QString("my-key"));
    QCOMPARE(keys[0].sha256, original.sha256);
}

void TestSshKeyManager::testPlainEntriesIgnored()
{
    Database db;
    auto* e = new Entry();
    e->setGroup(db.rootGroup());
    e->setTitle("bank");
    e->attachments()->set("scan.pdf", "-----BEGIN something-----"); // not a private key
    e->attachments()->set("fake", "-----BEGIN RSA PRIVATE KEY-----\nAAAA\n-----END RSA PRIVATE KEY-----\n"); // unparsable
    QVERIFY(SshKeyManager::list(&db).isEmpty());
    QVERIFY(SshKeyManager::list(nullptr).isEmpty());
}

void TestSshKeyManager::testRecycledKeysIgnored()
{
    Database db;
    auto* entry = SshKeyManager::generate(&db, nullptr, SshKeyManager::KeyType::Ed25519, 256, "gone", 0, nullptr);
    QVERIFY(entry);
    db.recycleEntry(entry);
    QVERIFY(SshKeyManager::list(&db).isEmpty());
}

void TestSshKeyManager::testBitSizes()
{
    using T = SshKeyManager::KeyType;
    QCOMPARE(SshKeyManager::bitSizes(T::Ed25519), QList<int>());
    QCOMPARE(SshKeyManager::bitSizes(T::Rsa), QList<int>({2048, 3072, 4096}));
    QCOMPARE(SshKeyManager::bitSizes(T::Ecdsa), QList<int>({256, 384, 521}));
    QCOMPARE(SshKeyManager::defaultBits(T::Rsa), 3072);
    QVERIFY(SshKeyManager::bitSizes(T::Rsa).contains(SshKeyManager::defaultBits(T::Rsa)));
    QVERIFY(SshKeyManager::bitSizes(T::Ecdsa).contains(SshKeyManager::defaultBits(T::Ecdsa)));
}

#include "TestSshKeyManager.moc"
