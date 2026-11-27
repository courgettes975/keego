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
#include <QTemporaryFile>
#include <QTest>

#include "core/Config.h"
#include "gui/Clipboard.h"

// Per-kind clearing delays and the optional confirmation (static helpers: no clipboard access needed)
class TestClipboardKinds : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void testDefaultsUseGeneralDelay();
    void testSpecificDelays();
    void testConfirmationOnlyForSecrets();

private:
    QTemporaryFile m_file;
};

QTEST_GUILESS_MAIN(TestClipboardKinds)

void TestClipboardKinds::init()
{
    QVERIFY(m_file.open());
    Config::createConfigFromFile(m_file.fileName());
    config()->set(Config::Security_ClearClipboardTimeout, 10);
}

void TestClipboardKinds::testDefaultsUseGeneralDelay()
{
    using K = Clipboard::Kind;
    for (auto kind : {K::Text, K::Username, K::Password, K::Token, K::Totp}) {
        QCOMPARE(Clipboard::timeoutForKind(kind), 10);
    }
    config()->set(Config::Security_ClearClipboardTimeout, 30);
    QCOMPARE(Clipboard::timeoutForKind(K::Totp), 30);
}

void TestClipboardKinds::testSpecificDelays()
{
    using K = Clipboard::Kind;
    config()->set(Config::Security_ClearClipboardTimeoutUsername, 5);
    config()->set(Config::Security_ClearClipboardTimeoutTotp, 30);
    config()->set(Config::Security_ClearClipboardTimeoutToken, 7);
    QCOMPARE(Clipboard::timeoutForKind(K::Username), 5);
    QCOMPARE(Clipboard::timeoutForKind(K::Totp), 30);
    QCOMPARE(Clipboard::timeoutForKind(K::Token), 7);
    // password and generic text always follow the general delay
    QCOMPARE(Clipboard::timeoutForKind(K::Password), 10);
    QCOMPARE(Clipboard::timeoutForKind(K::Text), 10);
    // -1 means "same as passwords" again
    config()->set(Config::Security_ClearClipboardTimeoutUsername, -1);
    QCOMPARE(Clipboard::timeoutForKind(K::Username), 10);
}

void TestClipboardKinds::testConfirmationOnlyForSecrets()
{
    using K = Clipboard::Kind;
    // off by default
    for (auto kind : {K::Text, K::Username, K::Password, K::Token, K::Totp}) {
        QVERIFY(!Clipboard::needsConfirmation(kind));
    }
    config()->set(Config::Security_ConfirmCopySecret, true);
    QVERIFY(Clipboard::needsConfirmation(K::Password));
    QVERIFY(Clipboard::needsConfirmation(K::Token));
    QVERIFY(Clipboard::needsConfirmation(K::Totp));
    QVERIFY(!Clipboard::needsConfirmation(K::Username));
    QVERIFY(!Clipboard::needsConfirmation(K::Text));
}

#include "TestClipboardKinds.moc"
