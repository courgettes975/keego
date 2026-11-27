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

#include <QApplication>
#include <QPushButton>
#include <QTest>
#include <QTreeWidget>

#include "core/Database.h"
#include "core/DevSecrets.h"
#include "core/Entry.h"
#include "crypto/Crypto.h"
#include "gui/reports/ReportsWidgetDevSecrets.h"

// The developer secrets report page is built without being shown; set KEEGO_UI_SHOT_DIR to keep an image.
class TestDevSecretsReport : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testRowsMaskingAndButtons();
};

QTEST_MAIN(TestDevSecretsReport)

void TestDevSecretsReport::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestDevSecretsReport::testRowsMaskingAndButtons()
{
    using namespace DevSecrets;
    const QString token = "ghp_" + QString(36, 'a');
    const QString dbPassword = "Sup3rS3cretPw";

    auto db = QSharedPointer<Database>::create();
    Spec git;
    git.kind = Kind::GitToken;
    git.title = "CI token";
    git.value = token;
    git.service = "github.com";
    git.account = "alice";
    git.expiryDays = 90;
    QVERIFY(create(db.data(), nullptr, git, nullptr));
    Spec conn;
    conn.kind = Kind::ConnectionString;
    conn.title = "prod db";
    conn.value = "postgresql://app:" + dbPassword + "@db.example.com:5432/shop";
    QVERIFY(create(db.data(), nullptr, conn, nullptr));
    Spec env;
    env.kind = Kind::EnvFile;
    env.title = "app .env";
    env.value = "API_URL=https://x.example\nSECRET_KEY=abcdef123456\n";
    QVERIFY(create(db.data(), nullptr, env, nullptr));

    ReportsWidgetDevSecrets widget;
    widget.resize(1000, 420);
    widget.loadSettings(db);

    auto* tree = widget.findChild<QTreeWidget*>();
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 3);

    // no secret is ever shown in full in the list
    for (int i = 0; i < 3; ++i) {
        for (int c = 0; c < tree->columnCount(); ++c) {
            const QString text = tree->topLevelItem(i)->text(c) + tree->topLevelItem(i)->toolTip(c);
            QVERIFY2(!text.contains(token), qPrintable(text));
            QVERIFY2(!text.contains(dbPassword), qPrintable(text));
            QVERIFY2(!text.contains("abcdef123456"), qPrintable(text));
        }
    }
    QVERIFY(tree->topLevelItem(1)->text(4).contains("****"));

    // no selection: only New and Import are active
    const auto buttons = widget.findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 5);
    for (auto* b : buttons) {
        const bool alwaysOn = b->text().startsWith("New") || b->text().startsWith("Import");
        QCOMPARE(b->isEnabled(), alwaysOn);
    }

    // a token: copy value and copy as NAME=value, no export
    tree->setCurrentItem(tree->topLevelItem(0));
    tree->topLevelItem(0)->setSelected(true);
    for (auto* b : buttons) {
        const bool exportButton = b->text().startsWith("Export");
        QCOMPARE(b->isEnabled(), !exportButton);
    }
    // a .env file: copy value and export, no NAME=value
    tree->setCurrentItem(tree->topLevelItem(2));
    tree->topLevelItem(2)->setSelected(true);
    for (auto* b : buttons) {
        const bool nameValue = b->text().startsWith("Copy as");
        QCOMPARE(b->isEnabled(), !nameValue);
    }

    const QString dir = qEnvironmentVariable("KEEGO_UI_SHOT_DIR");
    if (!dir.isEmpty()) {
        widget.show();
        QTest::qWait(200);
        QVERIFY(widget.grab().save(dir + "/devsecrets-report.png"));
    }
}

#include "TestDevSecretsReport.moc"
