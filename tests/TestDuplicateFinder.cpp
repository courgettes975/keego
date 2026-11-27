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

#include <QDateTime>
#include <QObject>
#include <QTest>

#include "core/Database.h"
#include "core/DuplicateFinder.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "crypto/Crypto.h"

class TestDuplicateFinder : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testNormalizeUrl();
    void testFindsSameAccount();
    void testDifferentUserOrSiteNotDuplicate();
    void testRequirePassword();
    void testRecycledEntriesIgnored();
    void testEmptyEntriesIgnored();
    void testSuggestedKeepIsMostRecent();
    void testRecycleExtras();
    void testPermanentDeletionWhenBinDisabled();

private:
    static Entry* add(Database& db, const QString& title, const QString& user, const QString& url,
                      const QString& password = QStringLiteral("pw"));
};

QTEST_GUILESS_MAIN(TestDuplicateFinder)

void TestDuplicateFinder::initTestCase()
{
    QVERIFY(Crypto::init());
}

Entry* TestDuplicateFinder::add(Database& db, const QString& title, const QString& user, const QString& url,
                                const QString& password)
{
    auto* entry = new Entry();
    entry->setGroup(db.rootGroup());
    entry->setTitle(title);
    entry->setUsername(user);
    entry->setUrl(url);
    entry->setPassword(password);
    return entry;
}

void TestDuplicateFinder::testNormalizeUrl()
{
    QCOMPARE(DuplicateFinder::normalizeUrl(""), QString());
    QCOMPARE(DuplicateFinder::normalizeUrl("https://www.Example.com/"), QString("example.com"));
    QCOMPARE(DuplicateFinder::normalizeUrl("http://example.com"), QString("example.com"));
    QCOMPARE(DuplicateFinder::normalizeUrl("example.com/path/"), QString("example.com/path"));
    QCOMPARE(DuplicateFinder::normalizeUrl("https://example.com:8443/x"), QString("example.com:8443/x"));
    QCOMPARE(DuplicateFinder::normalizeUrl("https://example.com#frag"), QString("example.com"));
    QVERIFY(DuplicateFinder::normalizeUrl("https://a.com") != DuplicateFinder::normalizeUrl("https://b.com"));
}

void TestDuplicateFinder::testFindsSameAccount()
{
    Database db;
    add(db, "GitHub", "alice", "https://github.com");
    add(db, " github ", "ALICE", "http://www.github.com/");
    add(db, "Other", "bob", "https://other.org");

    const auto groups = DuplicateFinder::find(&db);
    QCOMPARE(groups.size(), 1);
    QCOMPARE(groups[0].entries.size(), 2);
}

void TestDuplicateFinder::testDifferentUserOrSiteNotDuplicate()
{
    Database db;
    add(db, "GitHub", "alice", "https://github.com");
    add(db, "GitHub", "bob", "https://github.com");
    add(db, "GitHub", "alice", "https://gitlab.com");
    QVERIFY(DuplicateFinder::find(&db).isEmpty());
}

void TestDuplicateFinder::testRequirePassword()
{
    Database db;
    add(db, "Site", "u", "https://s.com", "one");
    add(db, "Site", "u", "https://s.com", "two");
    QCOMPARE(DuplicateFinder::find(&db).size(), 1);

    DuplicateFinder::Options options;
    options.requirePassword = true;
    QVERIFY(DuplicateFinder::find(&db, options).isEmpty());

    add(db, "Site", "u", "https://s.com", "one");
    const auto groups = DuplicateFinder::find(&db, options);
    QCOMPARE(groups.size(), 1);
    QCOMPARE(groups[0].entries.size(), 2);
}

void TestDuplicateFinder::testRecycledEntriesIgnored()
{
    Database db;
    auto* a = add(db, "Site", "u", "https://s.com");
    add(db, "Site", "u", "https://s.com");
    db.recycleEntry(a);
    QVERIFY(a->isRecycled());
    QVERIFY(DuplicateFinder::find(&db).isEmpty());
}

void TestDuplicateFinder::testEmptyEntriesIgnored()
{
    Database db;
    add(db, "", "", "");
    add(db, "", "", "");
    QVERIFY(DuplicateFinder::find(&db).isEmpty());
}

void TestDuplicateFinder::testSuggestedKeepIsMostRecent()
{
    Database db;
    auto* older = add(db, "Site", "u", "https://s.com");
    auto* newer = add(db, "Site", "u", "https://s.com");
    auto info = older->timeInfo();
    info.setLastModificationTime(QDateTime::currentDateTimeUtc().addDays(-10));
    older->setTimeInfo(info);
    info.setLastModificationTime(QDateTime::currentDateTimeUtc());
    newer->setTimeInfo(info);

    const auto groups = DuplicateFinder::find(&db);
    QCOMPARE(groups.size(), 1);
    QCOMPARE(groups[0].suggestedKeep, newer);
}

void TestDuplicateFinder::testRecycleExtras()
{
    Database db;
    db.metadata()->setRecycleBinEnabled(true);
    auto* a = add(db, "Site", "u", "https://s.com");
    auto* b = add(db, "Site", "u", "https://s.com");
    auto* c = add(db, "Site", "u", "https://s.com");

    const auto groups = DuplicateFinder::find(&db);
    QCOMPARE(groups.size(), 1);
    QCOMPARE(DuplicateFinder::recycleExtras(&db, groups[0], b), 2);
    QVERIFY(a->isRecycled());
    QVERIFY(c->isRecycled());
    QVERIFY(!b->isRecycled());
    QVERIFY(DuplicateFinder::find(&db).isEmpty());

    // a keep entry that is not part of the group changes nothing
    auto* stranger = add(db, "Other", "x", "https://o.com");
    QCOMPARE(DuplicateFinder::recycleExtras(&db, groups[0], stranger), 0);
}

void TestDuplicateFinder::testPermanentDeletionWhenBinDisabled()
{
    Database db;
    db.metadata()->setRecycleBinEnabled(false);
    QVERIFY(DuplicateFinder::permanentDeletion(&db));
    add(db, "Site", "u", "https://s.com");
    auto* b = add(db, "Site", "u", "https://s.com");
    const auto groups = DuplicateFinder::find(&db);
    QCOMPARE(DuplicateFinder::recycleExtras(&db, groups[0], b), 1);
    QCOMPARE(db.rootGroup()->entries().size(), 1);

    db.metadata()->setRecycleBinEnabled(true);
    QVERIFY(!DuplicateFinder::permanentDeletion(&db));
}

#include "TestDuplicateFinder.moc"
