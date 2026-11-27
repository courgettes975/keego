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
#include "core/Entry.h"
#include "crypto/Crypto.h"
#include "gui/reports/ReportsWidgetSshKeys.h"
#include "sshagent/SshKeyManager.h"

// The SSH keys report page is built without being shown; set KEEGO_UI_SHOT_DIR to keep an image.
class TestSshKeysReport : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testRowsAndButtons();
};

QTEST_MAIN(TestSshKeysReport)

void TestSshKeysReport::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestSshKeysReport::testRowsAndButtons()
{
    auto db = QSharedPointer<Database>::create();
    QVERIFY(SshKeyManager::generate(db.data(), nullptr, SshKeyManager::KeyType::Ed25519, 256, "alice@laptop", 365, nullptr));
    QVERIFY(SshKeyManager::generate(db.data(), nullptr, SshKeyManager::KeyType::Ecdsa, 256, "deploy@ci", 0, nullptr));

    ReportsWidgetSshKeys widget;
    widget.resize(1000, 420);
    widget.loadSettings(db);

    auto* tree = widget.findChild<QTreeWidget*>();
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 2);
    QStringList types;
    for (int i = 0; i < 2; ++i) {
        types << tree->topLevelItem(i)->text(1);
        QVERIFY(tree->topLevelItem(i)->text(2).startsWith("SHA256:"));
        QCOMPARE(tree->topLevelItem(i)->text(5), QString("Configured"));
    }
    types.sort();
    QCOMPARE(types, QStringList({"ecdsa-sha2-nistp256", "ssh-ed25519"}));
    for (int i = 0; i < 2; ++i) {
        if (tree->topLevelItem(i)->text(3) == "deploy@ci") {
            QCOMPARE(tree->topLevelItem(i)->text(4), QString("Never"));
        } else {
            QVERIFY(tree->topLevelItem(i)->text(4) != "Never");
        }
    }

    // no selection: only Generate and Import are active
    const auto buttons = widget.findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 6);
    for (auto* b : buttons) {
        const bool alwaysOn = b->text().startsWith("Generate") || b->text().startsWith("Import");
        QCOMPARE(b->isEnabled(), alwaysOn);
    }
    tree->setCurrentItem(tree->topLevelItem(0));
    tree->topLevelItem(0)->setSelected(true);
    for (auto* b : buttons) {
        QVERIFY2(b->isEnabled(), qPrintable(b->text()));
    }

    const QString dir = qEnvironmentVariable("KEEGO_UI_SHOT_DIR");
    if (!dir.isEmpty()) {
        widget.show();
        QTest::qWait(200);
        QVERIFY(widget.grab().save(dir + "/sshkeys-report.png"));
    }
}

#include "TestSshKeysReport.moc"
