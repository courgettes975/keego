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

#include "TestBrandTranslator.h"

#include <QCoreApplication>
#include <QTest>
#include <QTranslator>

#include "core/BrandTranslator.h"

QTEST_GUILESS_MAIN(TestBrandTranslator)

namespace
{
    // Minimal in-memory translator used as a delegate (stands for the real .qm catalogue)
    class FakeCatalogue : public QTranslator
    {
    public:
        QString translate(const char* context, const char* source, const char*, int) const override
        {
            Q_UNUSED(context);
            if (QByteArray(source) == "Welcome to KeePassXC %1") {
                return QStringLiteral("Bienvenue sur KeePassXC %1");
            }
            return {};
        }
        bool isEmpty() const override
        {
            return false;
        }
    };

    QString viaBrand(const BrandTranslator& t, const char* source)
    {
        return t.translate("Ctx", source, nullptr, -1);
    }
} // namespace

void TestBrandTranslator::testRebrand_data()
{
    QTest::addColumn<QString>("source");
    QTest::addColumn<QString>("expected");

    QTest::newRow("plain") << "About KeePassXC" << "About KEEGO";
    QTest::newRow("sentence") << "KeePassXC has failed to save the database." << "KEEGO has failed to save the database.";
    QTest::newRow("several") << "Import KeePassXC Settings from KeePassXC" << "Import KEEGO Settings from KEEGO";
    QTest::newRow("html") << "<b>KeePassXC</b> rocks" << "<b>KEEGO</b> rocks";
    QTest::newRow("alt spelling") << "Launch KeepassXC at system startup" << "Launch KEEGO at system startup";
}

void TestBrandTranslator::testRebrand()
{
    QFETCH(QString, source);
    QFETCH(QString, expected);
    BrandTranslator t;
    QCOMPARE(viaBrand(t, source.toUtf8().constData()), expected);
}

void TestBrandTranslator::testCreditsKeepUpstreamName()
{
    BrandTranslator t;
    // Credits to the original authors and the attribution of the About dialog keep the upstream name
    QCOMPARE(viaBrand(t, "Special thanks from the KeePassXC team go to debfx for creating the original KeePassX."),
             QString("Special thanks from the KeePassXC team go to debfx for creating the original KeePassX."));
    QCOMPARE(viaBrand(t, "Copyright KeePassXC Team"), QString("Copyright KeePassXC Team"));
    QCOMPARE(viaBrand(t, "KeePassXC 2.8.0 and KeePassX, copyright their respective authors, GPL version 2 or 3."),
             QString("KeePassXC 2.8.0 and KeePassX, copyright their respective authors, GPL version 2 or 3."));
    // KEEGO has its own companion components: browser extension and native messaging proxy
    QCOMPARE(viaBrand(t, "Install KeePassXC-Browser first"), QString("Install KEEGO Browser first"));
    QCOMPARE(viaBrand(t, "KeePassXC-Proxy not found"), QString("keego-proxy not found"));
    QCOMPARE(viaBrand(t, "Update the path of KeePassXC or keepassxc-proxy binaries"),
             QString("Update the path of KEEGO or keego-proxy binaries"));
    QCOMPARE(viaBrand(t, "KeePassXC uses KeePassXC-Browser"), QString("KEEGO uses KEEGO Browser"));
}

void TestBrandTranslator::testLowercaseIdentifiersNotRewritten()
{
    BrandTranslator t;
    // URLs, commands and file names use lowercase "keepassxc" and must never be rewritten:
    // the translator does not even intervene (null result, Qt shows the original text)
    QVERIFY(viaBrand(t, "See https://keepassxc.org/docs").isNull());
    QVERIFY(viaBrand(t, "Run keepassxc-cli --help").isNull());
    QCOMPARE(BrandTranslator::rebrand("See https://keepassxc.org/docs"), QString("See https://keepassxc.org/docs"));
}

void TestBrandTranslator::testCreditsAndForkNoticeAreProtectedInTranslations()
{
    // A translation may phrase the credit differently ("L'équipe de KeePassXC"): the English source decides
    class Fr : public QTranslator
    {
    public:
        QString translate(const char*, const char* source, const char*, int) const override
        {
            const QByteArray s(source);
            if (s.startsWith("Special thanks")) {
                return QStringLiteral("L'équipe de KeePassXC remercie debfx.");
            }
            if (s.startsWith("Unofficial fork")) {
                return QStringLiteral("Fork non officiel de KeePassXC, sans affiliation avec le projet KeePassXC.");
            }
            return {};
        }
        bool isEmpty() const override
        {
            return false;
        }
    } fr;
    BrandTranslator t;
    t.addDelegate(&fr);
    QCOMPARE(viaBrand(t, "Special thanks from the KeePassXC team go to debfx for creating the original KeePassX."),
             QStringLiteral("L'équipe de KeePassXC remercie debfx."));
    QCOMPARE(viaBrand(t, "Unofficial fork of KeePassXC, not affiliated with the KeePassXC project."),
             QStringLiteral("Fork non officiel de KeePassXC, sans affiliation avec le projet KeePassXC."));
    // an ordinary sentence is still rebranded
    QCOMPARE(viaBrand(t, "About KeePassXC"), QStringLiteral("About KEEGO"));
}

void TestBrandTranslator::testNoBrandReturnsNull()
{
    BrandTranslator t;
    // Strings without the brand are left to Qt's normal lookup (null result)
    QVERIFY(viaBrand(t, "Open database").isNull());
}

void TestBrandTranslator::testDelegateTranslationIsRebranded()
{
    FakeCatalogue catalogue;
    BrandTranslator t;
    t.addDelegate(&catalogue);
    // The translated text is rebranded, not the English source
    QCOMPARE(viaBrand(t, "Welcome to KeePassXC %1"), QString("Bienvenue sur KEEGO %1"));
    // Not in the catalogue: falls back to the rebranded source
    QCOMPARE(viaBrand(t, "About KeePassXC"), QString("About KEEGO"));
}

void TestBrandTranslator::testPluralPlaceholdersKept()
{
    BrandTranslator t;
    // %n must survive untouched so that QCoreApplication::translate can fill it in
    QCOMPARE(viaBrand(t, "KeePassXC found %n entries"), QString("KEEGO found %n entries"));
}
