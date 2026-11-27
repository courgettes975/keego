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

#include "TestFido2.h"

#include <QMessageAuthenticationCode>
#include <QTest>

#include "core/Database.h"
#include "core/Metadata.h"
#include "crypto/Crypto.h"
#include "crypto/Random.h"
#include "keys/CompositeKey.h"
#include "keys/PasswordKey.h"
#include "keys/fido2/Fido2Keyring.h"
#include "util/TemporaryFile.h"

QTEST_GUILESS_MAIN(TestFido2)

namespace
{
    /**
     * In-memory stand-in for a physical FIDO2 key. Each instance has its own device secret, so
     * two instances behave like two different hardware keys. hmac-secret = HMAC-SHA256(device, credId || salt).
     */
    class FakeKey : public Fido2Backend
    {
    public:
        explicit FakeKey(const QByteArray& deviceSecret = randomGen()->randomArray(32))
            : m_device(deviceSecret)
        {
        }

        bool makeCredential(const QString&, const QString&, QByteArray& credentialId, QString* error) override
        {
            if (m_failMake) {
                if (error) {
                    *error = QStringLiteral("user cancelled");
                }
                return false;
            }
            credentialId = randomGen()->randomArray(64);
            m_known.append(credentialId);
            return true;
        }

        bool hmacSecret(const QString&,
                        const QByteArray& credentialId,
                        const QByteArray& salt,
                        QByteArray& secret,
                        QString* error) override
        {
            ++m_calls;
            if (m_failGet || !m_known.contains(credentialId)) {
                if (error) {
                    *error = m_failGet ? QStringLiteral("device removed") : QStringLiteral("unknown credential");
                }
                return false;
            }
            secret = QMessageAuthenticationCode::hash(credentialId + salt, m_device, QCryptographicHash::Sha256);
            return true;
        }

        QByteArray m_device;
        QList<QByteArray> m_known;
        bool m_failMake = false;
        bool m_failGet = false;
        int m_calls = 0;
    };

    // hex helper for known-answer tests
    QByteArray hex(const char* s)
    {
        return QByteArray::fromHex(s);
    }
} // namespace

void TestFido2::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestFido2::testHkdfKnownAnswer()
{
    // RFC 5869, test case 1 (first 32 bytes of the 42-byte OKM)
    const auto ikm = QByteArray(22, '\x0b');
    const auto salt = hex("000102030405060708090a0b0c");
    const auto info = hex("f0f1f2f3f4f5f6f7f8f9");
    QCOMPARE(Fido2Keyring::hkdfSha256(ikm, salt, info),
             hex("3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf"));
}

void TestFido2::testWrapUnwrapRoundTrip()
{
    const auto secret = randomGen()->randomArray(32);
    const auto component = randomGen()->randomArray(32);
    const auto credId = randomGen()->randomArray(64);
    const auto salt = randomGen()->randomArray(32);

    QString error;
    const auto wrapped = Fido2Keyring::wrap(secret, salt, credId, component, &error);
    QVERIFY2(!wrapped.isEmpty(), qPrintable(error));
    // nonce (12) + ciphertext (32) + tag (16)
    QCOMPARE(wrapped.size(), 60);
    QVERIFY(!wrapped.contains(component));

    QByteArray out;
    QVERIFY(Fido2Keyring::unwrap(secret, salt, credId, wrapped, out));
    QCOMPARE(out, component);

    // two wraps of the same data differ (random nonce)
    QVERIFY(Fido2Keyring::wrap(secret, salt, credId, component, &error) != wrapped);
}

void TestFido2::testWrapRejectsWrongSecretAndTampering()
{
    const auto secret = randomGen()->randomArray(32);
    const auto component = randomGen()->randomArray(32);
    const auto credId = randomGen()->randomArray(64);
    const auto salt = randomGen()->randomArray(32);
    const auto wrapped = Fido2Keyring::wrap(secret, salt, credId, component, nullptr);

    QByteArray out;
    QVERIFY(!Fido2Keyring::unwrap(randomGen()->randomArray(32), salt, credId, wrapped, out));
    QVERIFY(out.isEmpty());

    for (int i = 0; i < wrapped.size(); ++i) {
        auto bad = wrapped;
        bad[i] = static_cast<char>(bad[i] ^ 0x01);
        QVERIFY2(!Fido2Keyring::unwrap(secret, salt, credId, bad, out), qPrintable(QString::number(i)));
    }
    QVERIFY(!Fido2Keyring::unwrap(secret, salt, credId, wrapped.left(59), out));
    QVERIFY(!Fido2Keyring::unwrap(secret, salt, credId, QByteArray(), out));
    QVERIFY(!Fido2Keyring::unwrap(secret.left(31), salt, credId, wrapped, out));
}

void TestFido2::testWrapIsBoundToCredential()
{
    const auto secret = randomGen()->randomArray(32);
    const auto component = randomGen()->randomArray(32);
    const auto credId = randomGen()->randomArray(64);
    const auto salt = randomGen()->randomArray(32);
    const auto wrapped = Fido2Keyring::wrap(secret, salt, credId, component, nullptr);

    QByteArray out;
    // same secret but a different credential id or salt must not unwrap
    QVERIFY(!Fido2Keyring::unwrap(secret, salt, randomGen()->randomArray(64), wrapped, out));
    QVERIFY(!Fido2Keyring::unwrap(secret, randomGen()->randomArray(32), credId, wrapped, out));
}

void TestFido2::testEnrollAndUnlock()
{
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QString error;

    QVERIFY(!data.isEnrolled());
    QVERIFY2(Fido2Keyring::enrollFirst(key, QStringLiteral("Feitian bureau"), data, component, &error),
             qPrintable(error));
    QVERIFY(data.isEnrolled());
    QCOMPARE(data.credentials.size(), 1);
    QCOMPARE(data.credentials.first().label, QStringLiteral("Feitian bureau"));
    QCOMPARE(data.rpId, QStringLiteral("keego.local"));
    QCOMPARE(component.size(), 32);

    QByteArray unlocked;
    QVERIFY2(Fido2Keyring::unlock(key, data, unlocked, &error), qPrintable(error));
    QCOMPARE(unlocked, component);
}

void TestFido2::testWrongDeviceCannotUnlock()
{
    FakeKey key;
    FakeKey other;
    Fido2KeyData data;
    QByteArray component;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, nullptr));

    // another key does not even know the credential
    QByteArray out;
    QString error;
    QVERIFY(!Fido2Keyring::unlock(other, data, out, &error));
    QVERIFY(out.isEmpty());
    QVERIFY(!error.isEmpty());

    // a device that knows the credential id but has another secret derives another hmac-secret: AEAD must fail
    FakeKey clone(randomGen()->randomArray(32));
    clone.m_known = key.m_known;
    QVERIFY(!Fido2Keyring::unlock(clone, data, out, &error));
    QVERIFY(out.isEmpty());
}

void TestFido2::testBackupKeyUnlocksSameComponent()
{
    FakeKey primary;
    FakeKey backup;
    Fido2KeyData data;
    QByteArray component;
    QString error;
    QVERIFY(Fido2Keyring::enrollFirst(primary, QStringLiteral("principale"), data, component, &error));
    QVERIFY2(Fido2Keyring::enrollAdditional(backup, QStringLiteral("secours"), component, data, &error),
             qPrintable(error));
    QCOMPARE(data.credentials.size(), 2);

    QByteArray viaPrimary;
    QByteArray viaBackup;
    QVERIFY(Fido2Keyring::unlock(primary, data, viaPrimary, &error));
    QVERIFY(Fido2Keyring::unlock(backup, data, viaBackup, &error));
    QCOMPARE(viaPrimary, component);
    QCOMPARE(viaBackup, component);

    // salts and wrapped blobs are per credential
    QVERIFY(data.credentials[0].salt != data.credentials[1].salt);
    QVERIFY(data.credentials[0].wrapped != data.credentials[1].wrapped);

    // the additional key requires the correct component size
    FakeKey third;
    QVERIFY(!Fido2Keyring::enrollAdditional(third, QStringLiteral("x"), QByteArray(5, 'a'), data, &error));
    QCOMPARE(data.credentials.size(), 2);
}

void TestFido2::testEnrollmentsAreIndependent()
{
    FakeKey key;
    Fido2KeyData d1;
    Fido2KeyData d2;
    QByteArray c1;
    QByteArray c2;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), d1, c1, nullptr));
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), d2, c2, nullptr));
    QVERIFY(c1 != c2);
    QVERIFY(d1.credentials.first().id != d2.credentials.first().id);
}

void TestFido2::testBackendFailuresArePropagated()
{
    FakeKey key;
    key.m_failMake = true;
    Fido2KeyData data;
    QByteArray component;
    QString error;
    QVERIFY(!Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, &error));
    QVERIFY(error.contains(QStringLiteral("cancelled")));
    QVERIFY(!data.isEnrolled());
    QVERIFY(component.isEmpty());

    key.m_failMake = false;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, &error));
    key.m_failGet = true;
    QByteArray out;
    QVERIFY(!Fido2Keyring::unlock(key, data, out, &error));
    QVERIFY(error.contains(QStringLiteral("removed")));

    // no credentials at all
    Fido2KeyData empty;
    QVERIFY(!Fido2Keyring::unlock(key, empty, out, &error));
}

void TestFido2::testRemoveCredential()
{
    FakeKey primary;
    FakeKey backup;
    Fido2KeyData data;
    QByteArray component;
    QVERIFY(Fido2Keyring::enrollFirst(primary, QStringLiteral("p"), data, component, nullptr));
    QVERIFY(Fido2Keyring::enrollAdditional(backup, QStringLiteral("b"), component, data, nullptr));

    QVERIFY(!data.removeCredential(5));
    QVERIFY(data.removeCredential(0));
    QCOMPARE(data.credentials.size(), 1);
    QCOMPARE(data.credentials.first().label, QStringLiteral("b"));

    QByteArray out;
    QVERIFY(!Fido2Keyring::unlock(primary, data, out, nullptr));
    QVERIFY(Fido2Keyring::unlock(backup, data, out, nullptr));
    QCOMPARE(out, component);
}

void TestFido2::testJsonRoundTrip()
{
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("Clé « bureau » é"), data, component, nullptr));

    const auto json = data.toJson();
    QVERIFY(!json.contains(component.toBase64()));

    Fido2KeyData parsed;
    QString error;
    QVERIFY2(Fido2KeyData::fromJson(json, parsed, &error), qPrintable(error));
    QCOMPARE(parsed.version, Fido2KeyData::FormatVersion);
    QCOMPARE(parsed.rpId, data.rpId);
    QCOMPARE(parsed.credentials.size(), 1);
    QCOMPARE(parsed.credentials.first().id, data.credentials.first().id);
    QCOMPARE(parsed.credentials.first().salt, data.credentials.first().salt);
    QCOMPARE(parsed.credentials.first().wrapped, data.credentials.first().wrapped);
    QCOMPARE(parsed.credentials.first().label, QStringLiteral("Clé « bureau » é"));

    // and the parsed data still unlocks
    QByteArray out;
    QVERIFY(Fido2Keyring::unlock(key, parsed, out, nullptr));
    QCOMPARE(out, component);
}

void TestFido2::testJsonRejectsBadInput_data()
{
    QTest::addColumn<QByteArray>("json");

    const auto id = QByteArray(64, 'i').toBase64();
    const auto salt = QByteArray(32, 's').toBase64();
    const auto wrapped = QByteArray(60, 'w').toBase64();
    const auto cred = QStringLiteral(R"({"id":"%1","label":"x","salt":"%2","wrapped":"%3"})")
                          .arg(QString::fromLatin1(id), QString::fromLatin1(salt), QString::fromLatin1(wrapped));

    QTest::newRow("empty") << QByteArray();
    QTest::newRow("not json") << QByteArray("hello");
    QTest::newRow("not an object") << QByteArray("[1,2]");
    QTest::newRow("no version") << QStringLiteral(R"({"rpId":"keego.local","credentials":[%1]})").arg(cred).toUtf8();
    QTest::newRow("future version")
        << QStringLiteral(R"({"version":99,"rpId":"keego.local","credentials":[%1]})").arg(cred).toUtf8();
    QTest::newRow("version zero")
        << QStringLiteral(R"({"version":0,"rpId":"keego.local","credentials":[%1]})").arg(cred).toUtf8();
    QTest::newRow("no credentials") << QByteArray(R"({"version":1,"rpId":"keego.local","credentials":[]})");
    QTest::newRow("empty rpId") << QStringLiteral(R"({"version":1,"rpId":"","credentials":[%1]})").arg(cred).toUtf8();
    QTest::newRow("bad base64 id")
        << QStringLiteral(R"({"version":1,"rpId":"keego.local","credentials":[{"id":"!!!","label":"x","salt":"%1","wrapped":"%2"}]})")
               .arg(QString::fromLatin1(salt), QString::fromLatin1(wrapped))
               .toUtf8();
    QTest::newRow("short salt")
        << QStringLiteral(R"({"version":1,"rpId":"keego.local","credentials":[{"id":"%1","label":"x","salt":"AAAA","wrapped":"%2"}]})")
               .arg(QString::fromLatin1(id), QString::fromLatin1(wrapped))
               .toUtf8();
    QTest::newRow("wrong wrapped size")
        << QStringLiteral(R"({"version":1,"rpId":"keego.local","credentials":[{"id":"%1","label":"x","salt":"%2","wrapped":"AAAA"}]})")
               .arg(QString::fromLatin1(id), QString::fromLatin1(salt))
               .toUtf8();
    QTest::newRow("missing id")
        << QStringLiteral(R"({"version":1,"rpId":"keego.local","credentials":[{"label":"x","salt":"%1","wrapped":"%2"}]})")
               .arg(QString::fromLatin1(salt), QString::fromLatin1(wrapped))
               .toUtf8();
    QTest::newRow("credential not an object")
        << QByteArray(R"({"version":1,"rpId":"keego.local","credentials":[7]})");
}

void TestFido2::testJsonRejectsBadInput()
{
    QFETCH(QByteArray, json);
    Fido2KeyData out;
    QString error;
    QVERIFY(!Fido2KeyData::fromJson(json, out, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!out.isEnrolled());
}

void TestFido2::testUnknownFieldsAreIgnored()
{
    // forward compatibility: fields added by a later 1.x writer must not break an older reader
    const auto id = QByteArray(64, 'i').toBase64();
    const auto salt = QByteArray(32, 's').toBase64();
    const auto wrapped = QByteArray(60, 'w').toBase64();
    const auto json =
        QStringLiteral(R"({"version":1,"rpId":"keego.local","future":{"a":1},"credentials":[{"id":"%1","label":"x","salt":"%2","wrapped":"%3","added":true}]})")
            .arg(QString::fromLatin1(id), QString::fromLatin1(salt), QString::fromLatin1(wrapped))
            .toUtf8();
    Fido2KeyData out;
    QString error;
    QVERIFY2(Fido2KeyData::fromJson(json, out, &error), qPrintable(error));
    QCOMPARE(out.credentials.size(), 1);
}

void TestFido2::testPublicCustomDataIntegration()
{
    QVariantMap pub;
    pub.insert("KPXC_PUBLIC_NAME", "My db");
    QVERIFY(!Fido2KeyData::isPresent(pub));

    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, nullptr));
    data.write(pub);

    QVERIFY(Fido2KeyData::isPresent(pub));
    QCOMPARE(pub.value("KPXC_PUBLIC_NAME").toString(), QStringLiteral("My db")); // neighbours untouched
    QCOMPARE(pub.size(), 2);

    Fido2KeyData read;
    QString error;
    QVERIFY2(Fido2KeyData::read(pub, read, &error), qPrintable(error));
    QCOMPARE(read.credentials.size(), 1);

    // a database without the extension: read fails cleanly, nothing is created
    QVariantMap plain;
    plain.insert("KPXC_PUBLIC_NAME", "x");
    QVERIFY(!Fido2KeyData::read(plain, read, &error));
    QCOMPARE(plain.size(), 1);

    Fido2KeyData::remove(pub);
    QVERIFY(!Fido2KeyData::isPresent(pub));
    QCOMPARE(pub.size(), 1);

    // writing an empty (no credentials) record removes the entry instead of storing garbage
    Fido2KeyData none;
    data.write(pub);
    none.write(pub);
    QVERIFY(!Fido2KeyData::isPresent(pub));
}

void TestFido2::testDatabaseRoundTripWithFido2Component()
{
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QString error;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, &error));

    TemporaryFile file;
    const auto path = file.fileName();

    {
        Database db;
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("master"));
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        QVERIFY(db.setKey(composite));
        db.metadata()->setName("secret db");
        data.write(db.publicCustomData());
        QVERIFY2(db.saveAs(path, Database::Atomic, QString(), &error), qPrintable(error));
    }

    // 1) the extension is readable before unlocking (no key)
    Fido2KeyData peeked;
    {
        Database peek;
        peek.open(path, nullptr, &error); // fails without a key but loads the public header
        QVERIFY2(Fido2KeyData::read(peek.publicCustomData(), peeked, &error), qPrintable(error));
        QCOMPARE(peeked.credentials.size(), 1);
    }

    // 2) password + FIDO2 component opens the database
    QByteArray unlocked;
    QVERIFY2(Fido2Keyring::unlock(key, peeked, unlocked, &error), qPrintable(error));
    {
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("master"));
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(unlocked));
        Database db;
        QVERIFY2(db.open(path, composite, &error), qPrintable(error));
        QCOMPARE(db.metadata()->name(), QStringLiteral("secret db"));
    }

    // 3) password alone, or password with a wrong component, does not open it
    {
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("master"));
        Database db;
        QVERIFY(!db.open(path, composite, &error));
    }
    {
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("master"));
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(randomGen()->randomArray(32)));
        Database db;
        QVERIFY(!db.open(path, composite, &error));
    }
}
