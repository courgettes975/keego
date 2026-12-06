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

#include <QObject>
#include <QTest>

#include "core/Database.h"
#include "core/DevSecrets.h"
#include "core/Entry.h"
#include "core/EntryAttributes.h"
#include "core/Group.h"
#include "crypto/Crypto.h"

using namespace DevSecrets;

namespace
{
    // Synthetic tokens built from repeated characters: they have the shape of real ones, but are not secrets.
    QString rep(QChar c, int n)
    {
        return QString(n, c);
    }
} // namespace

class TestDevSecrets : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testDetectKnownFormats();
    void testDetectRejectsOthers();
    void testDetectConnectionAndEnv();
    void testMask();
    void testEnvParseBasics();
    void testEnvQuotes();
    void testEnvMultilineAndUnterminated();
    void testEnvWarningsNeverContainValues();
    void testEnvRoundTrip();
    void testEnvNames();
    void testConnectionUrlStyle();
    void testConnectionKeyValueStyle();
    void testConnectionInvalid();
    void testMaskConnection();
    void testSuggestedEnvName();
    void testCreateEachKind();
    void testCreateEnvFileKeepsSecretProtected();
    void testCreateConnectionString();
    void testCreateErrorsCreateNothing();
    void testCreateExpiryAndProvider();
    void testListMasksSecrets();
    void testNonVaultEntriesIgnored();
};

QTEST_GUILESS_MAIN(TestDevSecrets)

void TestDevSecrets::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestDevSecrets::testDetectKnownFormats()
{
    struct Case
    {
        QString value;
        Kind kind;
        QString provider;
    };
    const QList<Case> cases = {
        {"ghp_" + rep('a', 36), Kind::GitToken, "GitHub"},
        {"github_pat_" + rep('B', 40), Kind::GitToken, "GitHub"},
        {"gho_" + rep('c', 36), Kind::GitToken, "GitHub"},
        {"glpat-" + rep('d', 20), Kind::GitToken, "GitLab"},
        {"AKIA" + rep('A', 16), Kind::ApiKey, "AWS"},
        {"xoxb-" + rep('1', 20), Kind::ApiKey, "Slack"},
        {"AIza" + rep('x', 35), Kind::ApiKey, "Google"},
        {"sk_live_" + rep('e', 24), Kind::ApiKey, "Stripe"},
        {"npm_" + rep('f', 36), Kind::ApiKey, "npm"},
        {"sk-" + rep('g', 30), Kind::ApiKey, ""},
    };
    for (const auto& c : cases) {
        const auto d = detect("  " + c.value + "\n"); // surrounding whitespace is ignored
        QVERIFY2(d.found, qPrintable(c.value.left(8)));
        QCOMPARE(d.kind, c.kind);
        QCOMPARE(d.provider, c.provider);
        QVERIFY(!d.description.isEmpty());
        QVERIFY(!d.description.contains(c.value)); // the description never echoes the secret
    }
}

void TestDevSecrets::testDetectRejectsOthers()
{
    QVERIFY(!detect("").found);
    QVERIFY(!detect("   ").found);
    QVERIFY(!detect("ghp_" + rep('a', 10)).found);          // too short
    QVERIFY(!detect("ghp_" + rep('a', 37)).found);          // too long
    QVERIFY(!detect("ghx_" + rep('a', 36)).found);          // unknown prefix
    QVERIFY(!detect("hello world").found);
    QVERIFY(!detect("ghp_" + rep('a', 36) + " extra").found); // anything after the token
    QVERIFY(!detect(rep('a', 5000)).found);                 // absurdly long
}

void TestDevSecrets::testDetectConnectionAndEnv()
{
    auto d = detect("postgresql://app:pw@db.example.com:5432/shop");
    QVERIFY(d.found);
    QCOMPARE(d.kind, Kind::ConnectionString);

    d = detect("Server=db.example.com;Database=shop;User Id=app;Password=pw;");
    QVERIFY(d.found);
    QCOMPARE(d.kind, Kind::ConnectionString);

    d = detect("API_URL=https://x.example\nTOKEN=abc\n");
    QVERIFY(d.found);
    QCOMPARE(d.kind, Kind::EnvFile);

    // a single NAME=value line is not enough to call it a .env file
    QVERIFY(!detect("TOKEN=abc").found);
}

void TestDevSecrets::testMask()
{
    QCOMPARE(mask(""), QString());
    QCOMPARE(mask("short"), QString("••••"));
    QCOMPARE(mask("exactly12chr"), QString("••••"));
    const QString token = "ghp_" + rep('a', 36);
    const QString m = mask(token);
    QVERIFY(m.startsWith("ghp_"));
    QVERIFY(m.endsWith("aa"));
    QVERIFY(m.size() < 10);
    QVERIFY(!m.contains(rep('a', 6)));
}

void TestDevSecrets::testEnvParseBasics()
{
    const auto vars = parseEnv("# comment\n\nA=1\nexport B=two\n  C = three  \nD=a=b=c\nE=\nF=x # inline\nG=y#notcomment\n");
    QCOMPARE(vars.size(), 7);
    QCOMPARE(vars[0].name, QString("A"));
    QCOMPARE(vars[0].value, QString("1"));
    QCOMPARE(vars[1].name, QString("B"));
    QCOMPARE(vars[1].value, QString("two"));
    QCOMPARE(vars[2].name, QString("C"));
    QCOMPARE(vars[2].value, QString("three"));
    QCOMPARE(vars[3].value, QString("a=b=c"));
    QCOMPARE(vars[4].value, QString());
    QCOMPARE(vars[5].value, QString("x"));
    QCOMPARE(vars[6].value, QString("y#notcomment")); // '#' not preceded by a space stays
    // CRLF files
    QCOMPARE(parseEnv("A=1\r\nB=2\r\n").size(), 2);
    QCOMPARE(parseEnv("A=1\r\nB=2\r\n")[1].value, QString("2"));
}

void TestDevSecrets::testEnvQuotes()
{
    const auto vars = parseEnv("A=\"hello world\"\nB='lit\\n$x'\nC=\"tab\\tq\\\"b\\\\s\" # c\nD=\"  padded  \"\n");
    QCOMPARE(vars.size(), 4);
    QCOMPARE(vars[0].value, QString("hello world"));
    QCOMPARE(vars[1].value, QString("lit\\n$x")); // single quotes: literal
    QCOMPARE(vars[2].value, QString("tab\tq\"b\\s"));
    QCOMPARE(vars[3].value, QString("  padded  "));
}

void TestDevSecrets::testEnvMultilineAndUnterminated()
{
    auto vars = parseEnv("KEY=\"-----BEGIN\nline2\n-----END\"\nNEXT=ok\n");
    QCOMPARE(vars.size(), 2);
    QCOMPARE(vars[0].value, QString("-----BEGIN\nline2\n-----END"));
    QCOMPARE(vars[1].name, QString("NEXT"));

    // an unterminated quote skips only that line, later lines are still read
    QStringList warnings;
    vars = parseEnv("BAD=\"never closed\nGOOD=1\n", &warnings);
    QVERIFY(!warnings.isEmpty());
    QVERIFY(warnings[0].contains("1"));
    QVERIFY(!vars.isEmpty());
    QCOMPARE(vars.last().name, QString("GOOD"));
}

void TestDevSecrets::testEnvWarningsNeverContainValues()
{
    QStringList warnings;
    const auto vars = parseEnv("OK=1\nthis line is junk with SECRETVALUE\n9BAD=x\n=novalue\n", &warnings);
    QCOMPARE(vars.size(), 1);
    QCOMPARE(warnings.size(), 3);
    QVERIFY(warnings[0].contains("2"));
    QVERIFY(warnings[1].contains("3"));
    for (const auto& w : warnings) {
        QVERIFY(!w.contains("SECRETVALUE"));
    }
}

void TestDevSecrets::testEnvRoundTrip()
{
    const QList<EnvVar> vars = {
        {"PLAIN", "value"},
        {"EMPTY", ""},
        {"SPACE", "two words"},
        {"HASH", "a # b"},
        {"QUOTES", "say \"hi\" and 'bye'"},
        {"BACKSLASH", "C:\\path\\to"},
        {"DOLLAR", "pa$$word"},
        {"MULTI", "line1\nline2\ttabbed"},
        {"UNICODE", "héllo ✓"},
        {"LEAD", " leading"},
        {"EQ", "a=b"},
        {"SUBST", "x$(id)`id`${HOME}"},
        {"META", "abc;id|cat&&rm>f<g(h)*?~!"},
        {"ESCAPED", "\\$ and \\` literal"},
    };
    const QString text = formatEnv(vars);
    const auto back = parseEnv(text);
    QCOMPARE(back.size(), vars.size());
    for (int i = 0; i < vars.size(); ++i) {
        QCOMPARE(back[i].name, vars[i].name);
        QCOMPARE(back[i].value, vars[i].value);
    }
    QVERIFY(text.contains("PLAIN=value\n")); // simple values stay unquoted
    // Shell-safe: $ and ` are escaped inside double quotes, shell metacharacters are always quoted
    QVERIFY(text.contains("SUBST=\"x\\$(id)\\`id\\`\\${HOME}\"\n"));
    QVERIFY(text.contains("META=\"abc;id|cat&&rm>f<g(h)*?~!\"\n"));
    QVERIFY(text.contains("DOLLAR=\"pa\\$\\$word\"\n"));
}

void TestDevSecrets::testEnvNames()
{
    QVERIFY(isValidEnvName("A"));
    QVERIFY(isValidEnvName("_x1"));
    QVERIFY(isValidEnvName("DATABASE_URL"));
    QVERIFY(!isValidEnvName(""));
    QVERIFY(!isValidEnvName("1A"));
    QVERIFY(!isValidEnvName("A-B"));
    QVERIFY(!isValidEnvName("A B"));
}

void TestDevSecrets::testConnectionUrlStyle()
{
    auto c = parseConnection("postgresql://app:p%40ss%2Fw@db.example.com:5432/shop?sslmode=require");
    QVERIFY(c.valid);
    QCOMPARE(c.scheme, QString("postgresql"));
    QCOMPARE(c.user, QString("app"));
    QCOMPARE(c.password, QString("p@ss/w")); // percent-decoded
    QVERIFY(c.hasPassword);
    QCOMPARE(c.host, QString("db.example.com"));
    QCOMPARE(c.port, 5432);
    QCOMPARE(c.database, QString("shop"));

    c = parseConnection("mongodb+srv://user:pw@cluster0.example.net/app");
    QVERIFY(c.valid);
    QCOMPARE(c.scheme, QString("mongodb+srv"));

    c = parseConnection("redis://cache.internal:6379/0");
    QVERIFY(c.valid);
    QVERIFY(!c.hasPassword);
}

void TestDevSecrets::testConnectionKeyValueStyle()
{
    const auto c = parseConnection("Server=db.example.com;Database=shop;User Id=app;Password='p;w';");
    QVERIFY(c.valid);
    QCOMPARE(c.host, QString("db.example.com"));
    QCOMPARE(c.database, QString("shop"));
    QCOMPARE(c.user, QString("app"));
    QVERIFY(c.hasPassword);
}

void TestDevSecrets::testConnectionInvalid()
{
    QVERIFY(!parseConnection("").valid);
    QVERIFY(!parseConnection("just some text").valid);
    QVERIFY(!parseConnection("ghp_" + rep('a', 36)).valid);
    QVERIFY(!parseConnection("A=1\nB=2").valid);
    QVERIFY(!parseConnection("http://").valid);
}

void TestDevSecrets::testMaskConnection()
{
    const QString url = "postgresql://app:Sup3rS3cret@db.example.com:5432/shop?sslmode=require";
    const QString masked = maskConnection(url);
    QCOMPARE(masked, QString("postgresql://app:****@db.example.com:5432/shop?sslmode=require"));
    QVERIFY(!masked.contains("Sup3rS3cret"));

    // no password: unchanged
    QCOMPARE(maskConnection("redis://cache.internal:6379/0"), QString("redis://cache.internal:6379/0"));
    QCOMPARE(maskConnection("redis://admin@cache.internal/0"), QString("redis://admin@cache.internal/0"));

    const QString kv = maskConnection("Server=s;User Id=u;pwd=Sup3rS3cret;Database=d");
    QVERIFY(!kv.contains("Sup3rS3cret"));
    QVERIFY(kv.contains("pwd=****"));
    QVERIFY(kv.contains("Server=s"));
    QVERIFY(kv.contains("Database=d"));
}

void TestDevSecrets::testSuggestedEnvName()
{
    QCOMPARE(suggestedEnvName(Kind::GitToken, "GitHub", "x"), QString("GITHUB_TOKEN"));
    QCOMPARE(suggestedEnvName(Kind::GitToken, "GitLab", "x"), QString("GITLAB_TOKEN"));
    QCOMPARE(suggestedEnvName(Kind::ConnectionString, "", "prod db"), QString("DATABASE_URL"));
    QCOMPARE(suggestedEnvName(Kind::ApiKey, "", "Stripe live key"), QString("STRIPE_LIVE_KEY"));
    QCOMPARE(suggestedEnvName(Kind::ApiKey, "", "  --my.key--  "), QString("MY_KEY"));
    QCOMPARE(suggestedEnvName(Kind::ApiKey, "", "9lives"), QString("_9LIVES"));
    QCOMPARE(suggestedEnvName(Kind::ApiKey, "Stripe", ""), QString("STRIPE_API_KEY"));
    QCOMPARE(suggestedEnvName(Kind::ApiKey, "", "!!!"), QString("SECRET"));
    QVERIFY(isValidEnvName(suggestedEnvName(Kind::ApiKey, "", "héllo wörld 2")));
}

void TestDevSecrets::testCreateEachKind()
{
    Database db;
    QString error;

    Spec api;
    api.kind = Kind::ApiKey;
    api.title = "Maps key";
    api.value = "AIza" + rep('x', 35);
    api.service = "maps";
    api.scopes = "production";
    auto* e1 = create(&db, nullptr, api, &error);
    QVERIFY2(e1, qPrintable(error));
    QCOMPARE(e1->group()->name(), QString("Developer secrets"));
    QCOMPARE(e1->password(), api.value);
    QCOMPARE(e1->tags(), QString("dev"));
    QVERIFY(isDevSecret(e1));
    QCOMPARE(e1->attributes()->value(attribute("Provider")), QString("Google")); // auto-detected

    Spec git;
    git.kind = Kind::GitToken;
    git.title = "CI token";
    git.value = "ghp_" + rep('a', 36);
    git.service = "https://github.com";
    git.account = "alice";
    git.scopes = "repo, read:org";
    auto* e2 = create(&db, nullptr, git, &error);
    QVERIFY2(e2, qPrintable(error));
    QCOMPARE(e2->username(), QString("alice"));
    QCOMPARE(e2->url(), QString("https://github.com"));
    QCOMPARE(e2->attributes()->value(attribute("Scopes")), QString("repo, read:org"));

    Spec oauth;
    oauth.kind = Kind::OAuthClient;
    oauth.title = "Login app";
    oauth.value = "client-secret-value-123";
    oauth.account = "client-id-123";
    oauth.scopes = "https://app.example/callback";
    auto* e3 = create(&db, nullptr, oauth, &error);
    QVERIFY2(e3, qPrintable(error));
    QCOMPARE(e3->username(), QString("client-id-123"));
    QCOMPARE(e3->password(), oauth.value);

    // default title when none is given
    Spec untitled;
    untitled.kind = Kind::ApiKey;
    untitled.value = "some-key-value-1234";
    auto* e4 = create(&db, nullptr, untitled, &error);
    QVERIFY(e4);
    QVERIFY(!e4->title().isEmpty());

    QCOMPARE(list(&db).size(), 4);
}

void TestDevSecrets::testCreateEnvFileKeepsSecretProtected()
{
    Database db;
    Spec spec;
    spec.kind = Kind::EnvFile;
    spec.title = "app .env";
    spec.value = "DB_PASSWORD=hunter2hunter2\nAPI_URL=https://x.example\n";
    QString error;
    auto* e = create(&db, nullptr, spec, &error);
    QVERIFY2(e, qPrintable(error));

    QVERIFY(e->password().isEmpty());
    QVERIFY(e->attributes()->isProtected("Env"));
    QCOMPARE(e->attributes()->value("Env"), spec.value);
    QCOMPARE(e->attributes()->value(attribute("Variables")), QString("DB_PASSWORD, API_URL"));
    // the public attributes carry names only, never values
    for (const auto& key : e->attributes()->keys()) {
        if (key != "Env") {
            QVERIFY2(!e->attributes()->value(key).contains("hunter2"), qPrintable(key));
        }
    }
    QCOMPARE(secretOf(e), spec.value);

    const auto items = list(&db);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].variables, QStringList({"DB_PASSWORD", "API_URL"}));
    QVERIFY(!items[0].masked.contains("hunter2"));
}

void TestDevSecrets::testCreateConnectionString()
{
    Database db;
    Spec spec;
    spec.kind = Kind::ConnectionString;
    spec.title = "prod db";
    spec.value = "postgresql://app:Sup3rS3cret@db.example.com:5432/shop";
    QString error;
    auto* e = create(&db, nullptr, spec, &error);
    QVERIFY2(e, qPrintable(error));
    QCOMPARE(e->password(), spec.value);
    QCOMPARE(e->username(), QString("app"));
    QCOMPARE(e->attributes()->value(attribute("Service")), QString("db.example.com:5432"));
    QCOMPARE(e->attributes()->value(attribute("Database")), QString("shop"));
    // custom attributes never contain the password (only the entry's own password field does)
    for (const auto& key : e->attributes()->keys()) {
        if (key != "Password") {
            QVERIFY2(!e->attributes()->value(key).contains("Sup3rS3cret"), qPrintable(key));
        }
    }
}

void TestDevSecrets::testCreateErrorsCreateNothing()
{
    Database db;
    QString error;
    Spec empty;
    empty.kind = Kind::ApiKey;
    empty.value = "   ";
    QVERIFY(!create(&db, nullptr, empty, &error));
    QVERIFY(!error.isEmpty());

    Spec badConn;
    badConn.kind = Kind::ConnectionString;
    badConn.value = "not a connection string";
    QVERIFY(!create(&db, nullptr, badConn, &error));

    Spec badEnv;
    badEnv.kind = Kind::EnvFile;
    badEnv.value = "just text\nwith no assignments\n";
    QVERIFY(!create(&db, nullptr, badEnv, &error));

    Spec huge;
    huge.kind = Kind::ApiKey;
    huge.value = QString(MaxSecretSize + 1, 'x');
    QVERIFY(!create(&db, nullptr, huge, &error));

    QVERIFY(!create(nullptr, nullptr, empty, &error));
    QVERIFY(db.rootGroup()->entriesRecursive().isEmpty());
    QVERIFY(db.rootGroup()->children().isEmpty()); // not even the group
}

void TestDevSecrets::testCreateExpiryAndProvider()
{
    Database db;
    Spec spec;
    spec.kind = Kind::GitToken;
    spec.value = "glpat-" + rep('z', 20);
    spec.expiryDays = 30;
    auto* e = create(&db, nullptr, spec, nullptr);
    QVERIFY(e);
    QVERIFY(e->timeInfo().expires());
    const qint64 days = QDateTime::currentDateTimeUtc().daysTo(e->timeInfo().expiryTime());
    QVERIFY2(days >= 29 && days <= 30, qPrintable(QString::number(days)));
    QCOMPARE(e->attributes()->value(attribute("Provider")), QString("GitLab"));

    // a provider given by the user wins over detection
    spec.provider = "Self-hosted";
    spec.value = "glpat-" + rep('y', 20);
    spec.expiryDays = 0;
    auto* e2 = create(&db, nullptr, spec, nullptr);
    QVERIFY(e2);
    QCOMPARE(e2->attributes()->value(attribute("Provider")), QString("Self-hosted"));
    QVERIFY(!e2->timeInfo().expires());
}

void TestDevSecrets::testListMasksSecrets()
{
    Database db;
    Spec a;
    a.kind = Kind::GitToken;
    a.title = "gh";
    a.value = "ghp_" + rep('q', 36);
    QVERIFY(create(&db, nullptr, a, nullptr));
    Spec c;
    c.kind = Kind::ConnectionString;
    c.title = "db";
    c.value = "mysql://u:TopSecretPw@h:3306/d";
    QVERIFY(create(&db, nullptr, c, nullptr));

    const auto items = list(&db);
    QCOMPARE(items.size(), 2);
    for (const auto& it : items) {
        QVERIFY(!it.masked.contains(rep('q', 8)));
        QVERIFY(!it.masked.contains("TopSecretPw"));
        QVERIFY(!it.masked.isEmpty());
    }
}

void TestDevSecrets::testNonVaultEntriesIgnored()
{
    Database db;
    auto* plain = new Entry();
    plain->setGroup(db.rootGroup());
    plain->setTitle("bank");
    plain->setPassword("pw");

    auto* forged = new Entry();
    forged->setGroup(db.rootGroup());
    forged->setTitle("forged");
    forged->attributes()->set(kindAttribute(), "not-a-kind");

    Spec s;
    s.kind = Kind::ApiKey;
    s.value = "some-key-value-1234";
    auto* real = create(&db, nullptr, s, nullptr);
    QVERIFY(real);
    auto* gone = create(&db, nullptr, s, nullptr);
    QVERIFY(gone);
    db.recycleEntry(gone);

    const auto items = list(&db);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].entry, real);
    QVERIFY(!isDevSecret(plain));
    QVERIFY(!isDevSecret(forged));
    QVERIFY(list(nullptr).isEmpty());
}

#include "TestDevSecrets.moc"
