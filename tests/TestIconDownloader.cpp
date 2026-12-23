/*
 *  Copyright (C) 2026 KeePassXC Team <team@keepassxc.org>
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

#include "TestIconDownloader.h"

#include <QTest>

#include "core/Config.h"
#include "gui/IconDownloader.h"

QTEST_GUILESS_MAIN(TestIconDownloader)

void TestIconDownloader::initTestCase()
{
    QLocale::setDefault(QLocale::c());
}

void TestIconDownloader::testIconDownloader()
{
    QFETCH(QString, url);
    QFETCH(QStringList, expectation);
    config()->set(Config::Security_IconDownloadFallback, false);

    IconDownloader downloader;
    downloader.setUrl(url);
    QStringList resolved_urls;
    for (const auto& resolved_url : downloader.m_urlsToTry) {
        resolved_urls.push_back(resolved_url.toString());
    }

    QCOMPARE(resolved_urls, expectation);
}

void TestIconDownloader::testIconDownloader_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<QStringList>("expectation");

    const QString keepassxc_favicon("https://keepassxc.org/favicon.ico");

    QTest::newRow("Invalid URL") << "http:sk/s.com" << QStringList{};
    QTest::newRow("Unsupported schema") << "ftp://google.com" << QStringList{};
    QTest::newRow("Missing schema") << "keepassxc.org" << QStringList{"https://keepassxc.org/favicon.ico"};
    QTest::newRow("Missing host") << "https:///register" << QStringList{};
    QTest::newRow("URL with path") << "https://keepassxc.org/register/here/"
                                   << QStringList{"https://keepassxc.org/register/here/favicon.ico", keepassxc_favicon};
    QTest::newRow("URL with path and query")
        << "https://keepassxc.org/register/here?login=me"
        << QStringList{"https://keepassxc.org/register/favicon.ico", keepassxc_favicon};
    QTest::newRow("URL with port") << "https://keepassxc.org:8080"
                                   << QStringList{"https://keepassxc.org:8080/favicon.ico"};
    QTest::newRow("2nd level domain") << "https://login.keepassxc.org"
                                      << QStringList{"https://login.keepassxc.org/favicon.ico", keepassxc_favicon};
    QTest::newRow("2nd level domain with additional fields")
        << "https://user:password@login.keepassxc.org:2021?test#1"
        << QStringList{"https://user:password@login.keepassxc.org:2021/favicon.ico",
                       "https://user:password@keepassxc.org:2021/favicon.ico",
                       keepassxc_favicon};
    QTest::newRow("2nd level domain (.co.uk special case), with subdomain")
        << "https://login.keepassxc.co.uk"
        << QStringList{"https://login.keepassxc.co.uk/favicon.ico", "https://keepassxc.co.uk/favicon.ico"};
    QTest::newRow("2nd level domain .co.uk special case")
        << "https://keepassxc.co.uk" << QStringList{"https://keepassxc.co.uk/favicon.ico"};
    QTest::newRow("2nd level domain with several subdomains")
        << "https://de.login.keepassxc.org"
        << QStringList{"https://de.login.keepassxc.org/favicon.ico", keepassxc_favicon};
    QTest::newRow("Raw IP with schema") << "https://134.130.155.184"
                                        << QStringList{"https://134.130.155.184/favicon.ico"};
    QTest::newRow("Raw IP") << "134.130.155.184" << QStringList{"https://134.130.155.184/favicon.ico"};
    QTest::newRow("Raw IP with schema and path")
        << "https://134.130.155.184/with/path/"
        << QStringList{"https://134.130.155.184/with/path/favicon.ico", "https://134.130.155.184/favicon.ico"};
    QTest::newRow("Raw IP with schema (https), path, and port")
        << "https://134.130.155.184:8080/test/"
        << QStringList{"https://134.130.155.184:8080/test/favicon.ico", "https://134.130.155.184:8080/favicon.ico"};
    QTest::newRow("Raw IP with schema (http), path, and port")
        << "134.130.155.184:8080/test/"
        << QStringList{"https://134.130.155.184:8080/test/favicon.ico", "https://134.130.155.184:8080/favicon.ico"};
    QTest::newRow("URL with username and password")
        << "https://user:password@keepassxc.org" << QStringList{"https://user:password@keepassxc.org/favicon.ico"};
    QTest::newRow("URL with username and password, several subdomains")
        << "https://user:password@de.login.keepassxc.org"
        << QStringList{"https://user:password@de.login.keepassxc.org/favicon.ico",
                       "https://user:password@keepassxc.org/favicon.ico",
                       "https://keepassxc.org/favicon.ico"};
    QTest::newRow("Raw IPv6 with schema")
        << "https://[2001:db8::1]" << QStringList{"https://[2001:db8::1]/favicon.ico"};
    QTest::newRow("Raw IPv6 with schema and port")
        << "https://[2001:db8::1]:8080" << QStringList{"https://[2001:db8::1]:8080/favicon.ico"};
    QTest::newRow("Raw IP with username and password")
        << "https://user:password@134.130.155.184" << QStringList{"https://user:password@134.130.155.184/favicon.ico"};
    QTest::newRow("Relative path should be preserved")
        << "https://test.com/rel-path/"
        << QStringList{"https://test.com/rel-path/favicon.ico", "https://test.com/favicon.ico"};
}

void TestIconDownloader::testHostsFromTitle()
{
    QFETCH(QString, title);
    QFETCH(QStringList, expectation);

    QCOMPARE(IconDownloader::hostsFromTitle(title), expectation);
}

void TestIconDownloader::testHostsFromTitle_data()
{
    QTest::addColumn<QString>("title");
    QTest::addColumn<QStringList>("expectation");

    QTest::newRow("Empty title") << "" << QStringList{};
    QTest::newRow("Brand name") << "GitHub" << QStringList{"github.com"};
    QTest::newRow("Host name") << "github.com" << QStringList{"github.com"};
    QTest::newRow("Host name in a sentence") << "impots.gouv.fr (perso)" << QStringList{"impots.gouv.fr"};
    QTest::newRow("Host name in an address")
        << "https://www.keepassxc.org/download" << QStringList{"keepassxc.org"};
    QTest::newRow("Host name of an e-mail address")
        << "Mon compte bob@example.org" << QStringList{"example.org"};
    QTest::newRow("Brand name and a word") << "GitHub - perso" << QStringList{"github.com"};
    QTest::newRow("Two words") << "Stack Overflow" << QStringList{"stackoverflow.com", "stack.com"};
    QTest::newRow("Accents are removed") << "Café Crème" << QStringList{"cafecreme.com", "cafe.com"};
    QTest::newRow("Long title keeps its first word") << "Amazon Prime famille perso" << QStringList{"amazon.com"};
    QTest::newRow("Private host name is left alone") << "nas.local" << QStringList{};
    QTest::newRow("Only digits") << "12345" << QStringList{};
    QTest::newRow("Too short") << "AB" << QStringList{};
    QTest::newRow("No latin letters") << QString::fromUtf8("\u0411\u0430\u043d\u043a") << QStringList{};
}

void TestIconDownloader::testTitleFallback()
{
    config()->set(Config::Security_IconDownloadFallback, false);
    config()->set(Config::Security_IconTitleFallback, true);

    const auto tried = [](IconDownloader& downloader) {
        QStringList urls;
        for (const auto& url : downloader.m_urlsToTry) {
            urls.push_back(url.toString());
        }
        return urls;
    };

    // The title only comes after the URL
    IconDownloader withUrl;
    withUrl.setUrl("https://keepassxc.org", "GitHub");
    QCOMPARE(tried(withUrl), (QStringList{"https://keepassxc.org/favicon.ico", "https://github.com/favicon.ico"}));

    // No URL: the title is all there is
    IconDownloader titleOnly;
    titleOnly.setUrl("", "github.com");
    QCOMPARE(tried(titleOnly), (QStringList{"https://github.com/favicon.ico"}));
    QVERIFY(titleOnly.hasUrlsToTry());

    // A website the URL already covers is not tried twice
    IconDownloader covered;
    covered.setUrl("https://github.com", "GitHub");
    QCOMPARE(tried(covered), (QStringList{"https://github.com/favicon.ico"}));

    // With the DuckDuckGo service enabled, it is asked first, like for a URL
    config()->set(Config::Security_IconDownloadFallback, true);
    IconDownloader duckDuckGo;
    duckDuckGo.setUrl("", "GitHub");
    QCOMPARE(tried(duckDuckGo),
             (QStringList{"https://icons.duckduckgo.com/ip3/github.com.ico", "https://github.com/favicon.ico"}));
    config()->set(Config::Security_IconDownloadFallback, false);

    // Option off: the title is ignored
    config()->set(Config::Security_IconTitleFallback, false);
    IconDownloader off;
    off.setUrl("", "GitHub");
    QVERIFY(!off.hasUrlsToTry());
    config()->set(Config::Security_IconTitleFallback, true);

    // A new request forgets the previous one
    IconDownloader reused;
    reused.setUrl("https://keepassxc.org", "GitHub");
    reused.setUrl("", "");
    QVERIFY(!reused.hasUrlsToTry());
}
