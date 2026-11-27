/*
 *  Copyright (C) 2020 KeePassXC Team <team@keepassxc.org>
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

#include "TestConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include "config-keepassx-tests.h"
#include "util/TemporaryFile.h"

QTEST_GUILESS_MAIN(TestConfig)

const QString oldTrueConfigPath = QString(KEEPASSX_TEST_DATA_DIR).append("/OutdatedConfig.ini");

void TestConfig::initTestCase()
{
    QLocale::setDefault(QLocale::c());
}

// upgrade config file with deprecated settings (all of which are set to non-default values)
void TestConfig::testUpgrade()
{
    TemporaryFile tempFile;

    QVERIFY(tempFile.copyFromFile(oldTrueConfigPath));
    Config::createConfigFromFile(tempFile.fileName());

    // value of new setting should be opposite the value of deprecated setting
    QVERIFY(!config()->get(Config::Security_PasswordsHidden).toBool());
    QVERIFY(config()->get(Config::Security_PasswordEmptyPlaceholder).toBool());

    tempFile.remove();
}

void TestConfig::testURLDoubleClickMigration()
{
    // Test migration from OpenURLOnDoubleClick to URLDoubleClickAction
    TemporaryFile tempFile;
    tempFile.open();

    // Create a config with old setting = true (open browser)
    QSettings oldConfig(tempFile.fileName(), QSettings::IniFormat);
    oldConfig.setValue("OpenURLOnDoubleClick", true);
    oldConfig.sync();
    tempFile.close();

    Config::createConfigFromFile(tempFile.fileName());

    // Should migrate to URLDoubleClickAction = 0 (open browser)
    QCOMPARE(config()->get(Config::URLDoubleClickAction).toInt(), 0);

    tempFile.remove();

    // Test migration from OpenURLOnDoubleClick = false (edit entry)
    TemporaryFile tempFile2;
    tempFile2.open();

    QSettings oldConfig2(tempFile2.fileName(), QSettings::IniFormat);
    oldConfig2.setValue("OpenURLOnDoubleClick", false);
    oldConfig2.sync();
    tempFile2.close();

    Config::createConfigFromFile(tempFile2.fileName());

    // Should migrate to URLDoubleClickAction = 2 (edit entry)
    QCOMPARE(config()->get(Config::URLDoubleClickAction).toInt(), 2);

    tempFile2.remove();
}

namespace
{
    // RAII helper: creates the ".portable" marker next to the test executable, removes it afterwards
    class PortableMarker
    {
    public:
        PortableMarker()
            : m_path(QCoreApplication::applicationDirPath() + "/.portable")
        {
            QFile f(m_path);
            m_ok = f.open(QIODevice::WriteOnly);
        }
        ~PortableMarker()
        {
            QFile::remove(m_path);
        }
        bool ok() const
        {
            return m_ok;
        }

    private:
        QString m_path;
        bool m_ok = false;
    };

    QString nat(const QString& p)
    {
        return QDir::toNativeSeparators(p);
    }
} // namespace

void TestConfig::testPortablePathConversion()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString base = QDir(tmp.path()).absoluteFilePath("usb/app");

    // Inside the application folder -> relative
    QCOMPARE(Config::toPortablePath(base + "/data/a.kdbx", base), nat("data/a.kdbx"));
    // Sibling folder on the same volume -> relative with ".."
    QCOMPARE(Config::toPortablePath(QDir(tmp.path()).absoluteFilePath("usb/other/b.kdbx"), base),
             nat("../other/b.kdbx"));
    // Empty, URL-like and already relative inputs are left untouched
    QCOMPARE(Config::toPortablePath(QString(), base), QString());
    QCOMPARE(Config::toPortablePath("sftp://host/dir/x.kdbx", base), QString("sftp://host/dir/x.kdbx"));
    QCOMPARE(Config::toPortablePath("data/a.kdbx", base), QString("data/a.kdbx"));
#ifdef Q_OS_WIN
    // Different drive letter cannot be expressed relatively -> stays absolute
    const QString otherDrive = base.startsWith("Z:", Qt::CaseInsensitive) ? "Y:/x/a.kdbx" : "Z:/x/a.kdbx";
    QCOMPARE(Config::toPortablePath(otherDrive, base), otherDrive);
#endif

    // Reading: relative -> absolute (native separators), absolute (legacy) and URLs untouched
    QCOMPARE(Config::fromPortablePath(nat("data/a.kdbx"), base), nat(base + "/data/a.kdbx"));
    QCOMPARE(Config::fromPortablePath(nat("../other/b.kdbx"), base),
             nat(QDir(tmp.path()).absoluteFilePath("usb/other/b.kdbx")));
    const QString legacyAbs = nat(QDir(tmp.path()).absoluteFilePath("old/c.kdbx"));
    QCOMPARE(Config::fromPortablePath(legacyAbs, base), legacyAbs);
    QCOMPARE(Config::fromPortablePath("sftp://host/dir/x.kdbx", base), QString("sftp://host/dir/x.kdbx"));
    QCOMPARE(Config::fromPortablePath(QString(), base), QString());
}

void TestConfig::testPortablePathRoundTrip()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString base = QDir(tmp.path()).absoluteFilePath("usb/app");
    // Same relative layout under two different "drive letters" (base folders) resolves to different absolutes
    const QString base2 = QDir(tmp.path()).absoluteFilePath("usb2/app");

    const QString dbPath = nat(base + "/data/a.kdbx");
    const QString stored = Config::toPortablePath(dbPath, base);
    QVERIFY(QDir::isRelativePath(stored));
    QCOMPARE(Config::fromPortablePath(stored, base), dbPath);
    QCOMPARE(Config::fromPortablePath(stored, base2), nat(base2 + "/data/a.kdbx"));
}

void TestConfig::testPortableConfigStoresRelativePaths()
{
    PortableMarker marker;
    QVERIFY(marker.ok());
    QVERIFY(Config::isPortable());

    const QString appDir = QCoreApplication::applicationDirPath();
    const QString db1 = nat(appDir + "/data/one.kdbx");
    const QString db2 = nat(appDir + "/data/two.kdbx");
    const QString key1 = nat(appDir + "/keys/one.keyx");

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString cfgFile = tmp.filePath("cfg.ini");
    const QString localFile = tmp.filePath("local.ini");
    Config::createConfigFromFile(cfgFile, localFile);

    config()->set(Config::LastDatabases, QStringList{db1, db2});
    config()->set(Config::LastActiveDatabase, db1);
    config()->set(Config::LastOpenedDatabases, QStringList{db1});
    QVariantHash keyFiles;
    keyFiles.insert(db1, key1);
    config()->set(Config::LastKeyFiles, keyFiles);
    QVariantHash challenge;
    challenge.insert(db1, QStringLiteral("1:2"));
    config()->set(Config::LastChallengeResponse, challenge);
    config()->sync();

    // Reading through Config returns absolute paths
    QCOMPARE(config()->get(Config::LastDatabases).toStringList(), (QStringList{db1, db2}));
    QCOMPARE(config()->get(Config::LastActiveDatabase).toString(), db1);
    QCOMPARE(config()->get(Config::LastOpenedDatabases).toStringList(), QStringList{db1});
    QCOMPARE(config()->get(Config::LastKeyFiles).toHash().value(db1).toString(), key1);
    // Hardware key slot descriptors are values, not paths: untouched
    QCOMPARE(config()->get(Config::LastChallengeResponse).toHash().value(db1).toString(), QString("1:2"));

    // The file on disk holds no absolute application path
    QFile raw(localFile);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QString content = QString::fromUtf8(raw.readAll());
    QVERIFY2(!content.contains(QDir::toNativeSeparators(appDir).replace("\\", "\\\\")), qPrintable(content));
    QVERIFY2(!content.contains(appDir), qPrintable(content));
    QVERIFY2(content.contains("one.kdbx"), qPrintable(content));

    // Simulate moving the whole application folder: new base folder, same relative content
    QSettings reread(localFile, QSettings::IniFormat);
    const QStringList storedList = reread.value("LastDatabases").toStringList();
    QCOMPARE(storedList.size(), 2);
    QVERIFY(QDir::isRelativePath(storedList.first()));
}

void TestConfig::testNonPortableConfigKeepsAbsolutePaths()
{
    QVERIFY(!Config::isPortable());

    const QString db = nat(QCoreApplication::applicationDirPath() + "/data/one.kdbx");
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    Config::createConfigFromFile(tmp.filePath("cfg.ini"), tmp.filePath("local.ini"));

    config()->set(Config::LastDatabases, QStringList{db});
    config()->set(Config::LastActiveDatabase, db);
    config()->sync();
    QCOMPARE(config()->get(Config::LastDatabases).toStringList(), QStringList{db});

    QSettings reread(tmp.filePath("local.ini"), QSettings::IniFormat);
    QCOMPARE(nat(reread.value("LastActiveDatabase").toString()), db);
}
