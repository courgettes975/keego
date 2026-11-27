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

#include <QTest>

#include "core/Database.h"
#include "core/Metadata.h"
#include "crypto/Crypto.h"
#include "keys/CompositeKey.h"
#include "keys/PasswordKey.h"
#include "keys/fido2/Fido2Keyring.h"
#include "keys/fido2/Fido2WindowsBackend.h"
#include "util/TemporaryFile.h"

/**
 * Manual test with a REAL authenticator (Windows only). Skipped unless KEEGO_FIDO2_HARDWARE=1.
 * It asks for the key (touch / PIN / fingerprint) 3 times: credential creation, wrapping, unlock.
 * It creates a throw-away non-resident credential for "keego.local"; nothing is stored on the key.
 */
class TestFido2Hardware : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testRealKeyEnrollUnlockAndDatabase();
    void testRealKeyEachCredentialAloneOpensDatabase();
};

QTEST_MAIN(TestFido2Hardware)

void TestFido2Hardware::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestFido2Hardware::testRealKeyEnrollUnlockAndDatabase()
{
#ifdef Q_OS_WIN
    if (qgetenv("KEEGO_FIDO2_HARDWARE") != "1") {
        QSKIP("Manual hardware test: set KEEGO_FIDO2_HARDWARE=1 and plug in a FIDO2 key.");
    }

    Fido2WindowsBackend backend;
    QString error;
    QVERIFY2(backend.isAvailable(&error), qPrintable(error));

    Fido2KeyData data;
    QByteArray component;
    qInfo("Step 1/3: creating a credential and wrapping the key (touch your key when asked)...");
    QVERIFY2(Fido2Keyring::enrollFirst(backend, QStringLiteral("Test key"), data, component, &error), qPrintable(error));
    QCOMPARE(component.size(), 32);

    TemporaryFile file;
    const auto path = file.fileName();
    {
        Database db;
        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create("master"));
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        QVERIFY(db.setKey(composite));
        db.metadata()->setName("hardware test");
        data.write(db.publicCustomData());
        QVERIFY2(db.saveAs(path, Database::Atomic, QString(), &error), qPrintable(error));
    }

    Fido2KeyData peeked;
    {
        Database peek;
        peek.open(path, nullptr, &error);
        QVERIFY2(Fido2KeyData::read(peek.publicCustomData(), peeked, &error), qPrintable(error));
    }

    QByteArray unlocked;
    qInfo("Step 3/3: unlocking (touch your key again)...");
    QVERIFY2(Fido2Keyring::unlock(backend, peeked, unlocked, &error), qPrintable(error));
    QCOMPARE(unlocked, component);

    auto composite = QSharedPointer<CompositeKey>::create();
    composite->addKey(QSharedPointer<PasswordKey>::create("master"));
    composite->addKey(QSharedPointer<Fido2ComponentKey>::create(unlocked));
    Database db;
    QVERIFY2(db.open(path, composite, &error), qPrintable(error));
    QCOMPARE(db.metadata()->name(), QStringLiteral("hardware test"));
#else
    QSKIP("Windows only.");
#endif
}

void TestFido2Hardware::testRealKeyEachCredentialAloneOpensDatabase()
{
#ifdef Q_OS_WIN
    // Needs an existing database with 2+ enrolled credentials: KEEGO_FIDO2_DB and KEEGO_FIDO2_PW
    const auto path = QString::fromLocal8Bit(qgetenv("KEEGO_FIDO2_DB"));
    const auto password = QString::fromLocal8Bit(qgetenv("KEEGO_FIDO2_PW"));
    if (qgetenv("KEEGO_FIDO2_HARDWARE") != "1" || path.isEmpty()) {
        QSKIP("Manual hardware test: set KEEGO_FIDO2_HARDWARE=1, KEEGO_FIDO2_DB and KEEGO_FIDO2_PW.");
    }

    QString error;
    Fido2KeyData all;
    {
        Database peek;
        peek.open(path, nullptr, &error);
        QVERIFY2(Fido2KeyData::read(peek.publicCustomData(), all, &error), qPrintable(error));
    }
    QVERIFY2(all.credentials.size() >= 2, "the database needs at least two enrolled keys");

    Fido2WindowsBackend backend;
    // keep ONE credential at a time (in memory only, the file is never modified)
    for (int keep = 0; keep < all.credentials.size(); ++keep) {
        Fido2KeyData only = all;
        only.credentials = {all.credentials[keep]};

        QByteArray component;
        qInfo("Credential %d/%d alone: touch your key...", keep + 1, static_cast<int>(all.credentials.size()));
        QVERIFY2(Fido2Keyring::unlock(backend, only, component, &error), qPrintable(error));

        auto composite = QSharedPointer<CompositeKey>::create();
        composite->addKey(QSharedPointer<PasswordKey>::create(password));
        composite->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        Database db;
        QVERIFY2(db.open(path, composite, &error), qPrintable(error));
    }
#else
    QSKIP("Windows only.");
#endif
}

#include "TestFido2Hardware.moc"
