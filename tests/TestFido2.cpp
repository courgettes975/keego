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
#include "format/KeePass2.h"
#include "keys/FileKey.h"
#include "keys/PasswordKey.h"
#ifdef Q_OS_WIN
#include "keys/fido2/Fido2WindowsBackend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#endif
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

namespace
{
    // light Argon2 parameters so the tests stay fast (the minimum the format accepts)
    bool quickWrap(const QByteArray& pw, const QByteArray& component, Fido2PasswordWrap& wrap, QString* error = nullptr)
    {
        return Fido2Keyring::wrapForPassword(pw, component, wrap, error, Fido2PasswordWrap::MinMemoryKiB, 1, 1);
    }
} // namespace

void TestFido2::testPasswordWrapRoundTrip()
{
    const auto component = randomGen()->randomArray(32);
    const auto pw = PasswordKey("recovery").rawKey();

    Fido2PasswordWrap wrap;
    QString error;
    QVERIFY2(quickWrap(pw, component, wrap, &error), qPrintable(error));
    QVERIFY(wrap.isValid());
    QCOMPARE(wrap.salt.size(), 32);
    QCOMPARE(wrap.wrapped.size(), 60);
    QVERIFY(!wrap.wrapped.contains(component)); // not stored in clear

    QByteArray out;
    QVERIFY(Fido2Keyring::unlockWithPassword(pw, wrap, out));
    QCOMPARE(out, component);

    // two wraps of the same component are independent (fresh salt and nonce)
    Fido2PasswordWrap other;
    QVERIFY(quickWrap(pw, component, other));
    QVERIFY(other.salt != wrap.salt);
    QVERIFY(other.wrapped != wrap.wrapped);

    // refuses a component that is not 32 bytes and a hash that is not 32 bytes
    QVERIFY(!quickWrap(pw, QByteArray(16, 'x'), wrap));
    QVERIFY(!quickWrap(QByteArray(5, 'x'), component, wrap));
}

void TestFido2::testPasswordWrapRejectsWrongPasswordAndTampering()
{
    const auto component = randomGen()->randomArray(32);
    const auto pw = PasswordKey("recovery").rawKey();
    Fido2PasswordWrap wrap;
    QVERIFY(quickWrap(pw, component, wrap));

    QByteArray out;
    // wrong password
    QVERIFY(!Fido2Keyring::unlockWithPassword(PasswordKey("Recovery").rawKey(), wrap, out));
    QVERIFY(out.isEmpty());
    QVERIFY(!Fido2Keyring::unlockWithPassword(PasswordKey("").rawKey(), wrap, out));

    // any change of the stored bytes or of the stretch parameters is detected
    auto tamper = wrap;
    tamper.wrapped[20] = static_cast<char>(tamper.wrapped[20] ^ 1);
    QVERIFY(!Fido2Keyring::unlockWithPassword(pw, tamper, out));
    tamper = wrap;
    tamper.salt[0] = static_cast<char>(tamper.salt[0] ^ 1);
    QVERIFY(!Fido2Keyring::unlockWithPassword(pw, tamper, out));
    tamper = wrap;
    tamper.iterations = 2;
    QVERIFY(!Fido2Keyring::unlockWithPassword(pw, tamper, out));
    tamper = wrap;
    tamper.parallelism = 2;
    QVERIFY(!Fido2Keyring::unlockWithPassword(pw, tamper, out));
    // invalid parameters never reach Argon2
    tamper = wrap;
    tamper.memoryKiB = Fido2PasswordWrap::MaxMemoryKiB + 1;
    QVERIFY(!Fido2Keyring::unlockWithPassword(pw, tamper, out));

    // the right password still works
    QVERIFY(Fido2Keyring::unlockWithPassword(pw, wrap, out));
    QCOMPARE(out, component);
}

void TestFido2::testPasswordWrapJson()
{
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, nullptr));
    QVERIFY(!data.keyOnly);
    QVERIFY(!data.toJson().contains("passwordWrap")); // password + key records are unchanged

    const auto pw = PasswordKey("recovery").rawKey();
    QVERIFY(quickWrap(pw, component, data.passwordWrap));
    data.keyOnly = true;

    const auto json = data.toJson();
    QVERIFY(!json.contains(component.toBase64()));

    Fido2KeyData parsed;
    QString error;
    QVERIFY2(Fido2KeyData::fromJson(json, parsed, &error), qPrintable(error));
    QVERIFY(parsed.keyOnly);
    QCOMPARE(parsed.passwordWrap.salt, data.passwordWrap.salt);
    QCOMPARE(parsed.passwordWrap.wrapped, data.passwordWrap.wrapped);
    QCOMPARE(parsed.passwordWrap.memoryKiB, data.passwordWrap.memoryKiB);
    QCOMPARE(parsed.passwordWrap.iterations, data.passwordWrap.iterations);
    QCOMPARE(parsed.passwordWrap.parallelism, data.passwordWrap.parallelism);

    // both ways give the same component
    QByteArray viaKey;
    QByteArray viaPassword;
    QVERIFY(Fido2Keyring::unlock(key, parsed, viaKey, nullptr));
    QVERIFY(Fido2Keyring::unlockWithPassword(pw, parsed.passwordWrap, viaPassword));
    QCOMPARE(viaKey, component);
    QCOMPARE(viaPassword, component);

    // a record written by an older reader (no field) is read as "password and key"
    QVERIFY(!data.credentials.isEmpty());
    Fido2KeyData legacy = data;
    legacy.keyOnly = false;
    QVERIFY(Fido2KeyData::fromJson(legacy.toJson(), parsed, &error));
    QVERIFY(!parsed.keyOnly);
}

void TestFido2::testPasswordWrapJsonRejectsHostileParameters_data()
{
    QTest::addColumn<QString>("passwordWrap");

    const auto salt = QString::fromLatin1(QByteArray(32, 's').toBase64());
    const auto wrapped = QString::fromLatin1(QByteArray(60, 'w').toBase64());
    const auto make = [&](const QString& memory, const QString& iterations, const QString& parallelism) {
        return QStringLiteral(R"({"salt":"%1","memoryKiB":%2,"iterations":%3,"parallelism":%4,"wrapped":"%5"})")
            .arg(salt, memory, iterations, parallelism, wrapped);
    };

    QTest::newRow("memory too large (denial of service)") << make("4000000", "4", "2");
    QTest::newRow("memory huge") << make("4294967295", "4", "2");
    QTest::newRow("memory too small") << make("1024", "4", "2");
    QTest::newRow("memory negative") << make("-1", "4", "2");
    QTest::newRow("iterations too many") << make("131072", "100000", "2");
    QTest::newRow("iterations zero") << make("131072", "0", "2");
    QTest::newRow("parallelism too many") << make("131072", "4", "999");
    QTest::newRow("parallelism zero") << make("131072", "4", "0");
    QTest::newRow("not an object") << QStringLiteral("7");
    QTest::newRow("empty object") << QStringLiteral("{}");
    QTest::newRow("memory not a number") << make("\"big\"", "4", "2");
    QTest::newRow("short salt")
        << QStringLiteral(R"({"salt":"AAAA","memoryKiB":131072,"iterations":4,"parallelism":2,"wrapped":"%1"})").arg(wrapped);
    QTest::newRow("short wrapped")
        << QStringLiteral(R"({"salt":"%1","memoryKiB":131072,"iterations":4,"parallelism":2,"wrapped":"AAAA"})").arg(salt);
}

void TestFido2::testPasswordWrapJsonRejectsHostileParameters()
{
    // A bad recovery wrap makes the whole record unusable rather than half trusted: the record is public and
    // read before unlocking, so the Argon2 parameters it announces must stay bounded.
    QFETCH(QString, passwordWrap);
    const auto id = QString::fromLatin1(QByteArray(64, 'i').toBase64());
    const auto salt = QString::fromLatin1(QByteArray(32, 's').toBase64());
    const auto wrapped = QString::fromLatin1(QByteArray(60, 'w').toBase64());
    const auto json = QStringLiteral(R"({"version":1,"rpId":"keego.local","credentials":[{"id":"%1","label":"x","salt":"%2","wrapped":"%3"}],"passwordWrap":%4})")
                          .arg(id, salt, wrapped, passwordWrap)
                          .toUtf8();
    Fido2KeyData out;
    QString error;
    QVERIFY(!Fido2KeyData::fromJson(json, out, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!out.keyOnly);
    QVERIFY(!out.isEnrolled());
}

void TestFido2::testKeyOnlyDatabaseOpensWithKeyOrPassword()
{
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QString error;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, &error));
    const auto pwKey = PasswordKey("recovery").rawKey();
    QVERIFY(quickWrap(pwKey, component, data.passwordWrap, &error));
    data.keyOnly = true;

    TemporaryFile file;
    const auto path = file.fileName();
    {
        // the database key is the FIDO2 component alone: no password component
        Database db;
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        QVERIFY(db.setKey(composite));
        db.metadata()->setName("key alone db");
        data.write(db.publicCustomData());
        QVERIFY2(db.saveAs(path, Database::Atomic, QString(), &error), qPrintable(error));
    }

    // the record is readable before unlocking and says "key alone"
    Fido2KeyData peeked;
    {
        Database peek;
        peek.open(path, nullptr, &error);
        QVERIFY2(Fido2KeyData::read(peek.publicCustomData(), peeked, &error), qPrintable(error));
        QVERIFY(peeked.keyOnly);
    }

    // 1) with the key alone (no password at all)
    {
        QByteArray viaKey;
        QVERIFY2(Fido2Keyring::unlock(key, peeked, viaKey, &error), qPrintable(error));
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(viaKey));
        Database db;
        QVERIFY2(db.open(path, composite, &error), qPrintable(error));
        QCOMPARE(db.metadata()->name(), QStringLiteral("key alone db"));
    }

    // 2) with the recovery password alone (the key is not needed, it may be lost)
    {
        const int callsBefore = key.m_calls;
        QByteArray viaPassword;
        QVERIFY(Fido2Keyring::unlockWithPassword(PasswordKey("recovery").rawKey(), peeked.passwordWrap, viaPassword));
        QCOMPARE(key.m_calls, callsBefore); // the hardware is not asked
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(viaPassword));
        Database db;
        QVERIFY2(db.open(path, composite, &error), qPrintable(error));
        QCOMPARE(db.metadata()->name(), QStringLiteral("key alone db"));
    }

    // 3) the password alone as a composite password component does NOT open it (it is not part of the key)
    {
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("recovery"));
        Database db;
        QVERIFY(!db.open(path, composite, &error));
    }

    // 4) a wrong recovery password gives nothing
    {
        QByteArray out;
        QVERIFY(!Fido2Keyring::unlockWithPassword(PasswordKey("wrong").rawKey(), peeked.passwordWrap, out));
    }

    // 5) a different key (not enrolled) cannot open it either
    {
        FakeKey stranger;
        QByteArray out;
        QVERIFY(!Fido2Keyring::unlock(stranger, peeked, out, nullptr));
    }
}

void TestFido2::testKeyOnlyWithoutRecoveryPassword()
{
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QString error;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("a"), data, component, &error));
    data.keyOnly = true; // key alone, no recovery wrap

    const auto json = data.toJson();
    QVERIFY(json.contains("\"keyOnly\":true"));
    QVERIFY(!json.contains("passwordWrap"));

    Fido2KeyData parsed;
    QVERIFY2(Fido2KeyData::fromJson(json, parsed, &error), qPrintable(error));
    QVERIFY(parsed.keyOnly);
    QVERIFY(!parsed.passwordWrap.isValid());

    // the database opens with the key alone, and only with it
    TemporaryFile file;
    const auto path = file.fileName();
    {
        Database db;
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        QVERIFY(db.setKey(composite));
        data.write(db.publicCustomData());
        QVERIFY2(db.saveAs(path, Database::Atomic, QString(), &error), qPrintable(error));
    }
    Fido2KeyData peeked;
    {
        Database peek;
        peek.open(path, nullptr, &error);
        QVERIFY2(Fido2KeyData::read(peek.publicCustomData(), peeked, &error), qPrintable(error));
        QVERIFY(peeked.keyOnly);
    }
    QByteArray viaKey;
    QVERIFY2(Fido2Keyring::unlock(key, peeked, viaKey, &error), qPrintable(error));
    auto composite = QSharedPointer<CompositeKey>::create();
    composite->addKey(QSharedPointer<Fido2ComponentKey>::create(viaKey));
    Database db;
    QVERIFY2(db.open(path, composite, &error), qPrintable(error));

    // a stale recovery wrap is never written when the flag is off
    Fido2KeyData off = data;
    off.keyOnly = false;
    QVERIFY(!off.toJson().contains("keyOnly"));
}

void TestFido2::testJsonLimits()
{
    const auto id = QByteArray(64, 'i').toBase64();
    const auto salt = QByteArray(32, 's').toBase64();
    const auto wrapped = QByteArray(60, 'w').toBase64();
    const auto make = [&](int count) {
        QStringList items;
        for (int i = 0; i < count; ++i) {
            items << QStringLiteral(R"({"id":"%1","label":"k%2","salt":"%3","wrapped":"%4"})")
                         .arg(QString::fromLatin1(id),
                              QString::number(i),
                              QString::fromLatin1(salt),
                              QString::fromLatin1(wrapped));
        }
        return QStringLiteral(R"({"version":1,"rpId":"keego.local","credentials":[%1]})").arg(items.join(',')).toUtf8();
    };

    Fido2KeyData out;
    QString error;
    // a sane number of keys is accepted ...
    QVERIFY2(Fido2KeyData::fromJson(make(Fido2KeyData::MaxCredentials), out, &error), qPrintable(error));
    QCOMPARE(out.credentials.size(), static_cast<int>(Fido2KeyData::MaxCredentials));
    // ... a hostile file cannot make the unlock loop prompt hundreds of times
    QVERIFY(!Fido2KeyData::fromJson(make(Fido2KeyData::MaxCredentials + 1), out, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!Fido2KeyData::fromJson(make(5000), out, &error));

    // oversized documents are refused before parsing
    QByteArray huge = make(1);
    huge.insert(huge.size() - 2, QByteArray(Fido2KeyData::MaxJsonSize, ' '));
    QVERIFY(!Fido2KeyData::fromJson(huge, out, &error));

    // enrolling one key too many is refused as well
    FakeKey key;
    Fido2KeyData data;
    QByteArray component;
    QVERIFY(Fido2Keyring::enrollFirst(key, QStringLiteral("0"), data, component, nullptr));
    for (int i = 1; i < Fido2KeyData::MaxCredentials; ++i) {
        QVERIFY(Fido2Keyring::enrollAdditional(key, QString::number(i), component, data, &error));
    }
    QCOMPARE(data.credentials.size(), static_cast<int>(Fido2KeyData::MaxCredentials));
    QVERIFY(!Fido2Keyring::enrollAdditional(key, QStringLiteral("too many"), component, data, &error));
    QCOMPARE(data.credentials.size(), static_cast<int>(Fido2KeyData::MaxCredentials));
}

void TestFido2::testKdbx3ConversionKeepsFido2Openable()
{
    // Choosing the legacy KDBX 3 / AES-KDF format must never drop the FIDO2 record (it would make the
    // database unrecoverable): the writer has to keep KDBX 4 because of the public custom data.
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
        data.write(db.publicCustomData());
        auto aes = KeePass2::uuidToKdf(KeePass2::KDF_AES_KDBX3);
        aes->setRounds(1000);
        QVERIFY(db.changeKdf(aes));
        QVERIFY2(db.saveAs(path, Database::Atomic, QString(), &error), qPrintable(error));
        QVERIFY2(db.formatVersion() >= KeePass2::FILE_VERSION_4, "FIDO2 databases must stay KDBX 4");
    }

    Fido2KeyData peeked;
    {
        Database peek;
        peek.open(path, nullptr, &error);
        QVERIFY2(Fido2KeyData::read(peek.publicCustomData(), peeked, &error), qPrintable(error));
    }
    QByteArray unlocked;
    QVERIFY2(Fido2Keyring::unlock(key, peeked, unlocked, &error), qPrintable(error));
    auto composite = QSharedPointer<CompositeKey>::create();
    composite->addKey(QSharedPointer<PasswordKey>::create("master"));
    composite->addKey(QSharedPointer<Fido2ComponentKey>::create(unlocked));
    Database db;
    QVERIFY2(db.open(path, composite, &error), qPrintable(error));
}

void TestFido2::testKeyfileAndFido2ComponentOrder()
{
    // The key components are hashed in insertion order. The settings page and the unlock page must add
    // them in the same order (password, key file, FIDO2); a mismatch would lock the user out.
    const auto component = randomGen()->randomArray(32);
    TemporaryFile keyfile;
    QVERIFY(keyfile.open());
    keyfile.write(randomGen()->randomArray(64));
    keyfile.close();

    const auto build = [&](bool fidoFirst) {
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("master"));
        auto fk = QSharedPointer<FileKey>::create();
        QString err;
        fk->load(keyfile.fileName(), &err);
        if (fidoFirst) {
            composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
            composite->addKey(fk);
        } else {
            composite->addKey(fk);
            composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        }
        return composite;
    };

    // documents the pitfall: the order matters ...
    QVERIFY(build(false)->rawKey() != build(true)->rawKey());
    // ... and the supported order (password, key file, FIDO2) is deterministic
    QCOMPARE(build(false)->rawKey(), build(false)->rawKey());
}

void TestFido2::testWebauthnIsLoadedFromSystem32()
{
#ifdef Q_OS_WIN
    // Plant a (valid but unrelated) DLL named webauthn.dll next to the executable BEFORE the first use of
    // the backend: it must never be the one that gets loaded (DLL search-order hijacking).
    const auto planted = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("webauthn.dll");
    QFile::remove(planted);
    const auto system32 = qEnvironmentVariable("SystemRoot") + "/System32";
    QVERIFY(QFile::copy(system32 + "/version.dll", planted));
    struct Cleanup
    {
        QString path;
        ~Cleanup()
        {
            QFile::remove(path);
        }
    } cleanup{planted};

    Fido2WindowsBackend backend;
    QString error;
    QVERIFY2(backend.isAvailable(&error), qPrintable(error));
    const auto loaded = QDir::fromNativeSeparators(Fido2WindowsBackend::loadedLibraryPath()).toLower();
    QVERIFY2(loaded.startsWith(QDir::fromNativeSeparators(system32).toLower()), qPrintable(loaded));
#else
    QSKIP("Windows only.");
#endif
}
