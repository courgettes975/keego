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
#include <QFile>
#include <QPushButton>
#include <QTemporaryFile>
#include <QTest>
#include <QTreeWidget>

#include "config-keepassx-tests.h"
#include "core/CertificateVault.h"
#include "core/Config.h"
#include "core/Database.h"
#include "crypto/Crypto.h"
#include "gui/reports/ReportsWidgetCertificates.h"

// The report page is built without being shown; its rows are checked and an image can be saved
// (set KEEGO_UI_SHOT_DIR to keep it).
class TestCertificatesReport : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void testRowsAndStatus();
    void testEmptyDatabase();
};

QTEST_MAIN(TestCertificatesReport)

namespace
{
    QByteArray file(const QString& name)
    {
        QFile f(QString("%1/certs/%2").arg(KEEPASSX_TEST_DATA_DIR, name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
} // namespace

void TestCertificatesReport::initTestCase()
{
    QVERIFY(Crypto::init());
}

void TestCertificatesReport::testRowsAndStatus()
{
    static QTemporaryFile cfg;
    QVERIFY(cfg.open());
    Config::createConfigFromFile(cfg.fileName());
    config()->set(Config::Security_CertificateAlertDays, 9000); // ~25 years: the 2046 certificate counts as "soon"

    auto db = QSharedPointer<Database>::create();
    QString error;
    QVERIFY2(CertificateVault::importData(db.data(), nullptr, "expired.pem", file("test-expired.pem"), {}, &error),
             qPrintable(error));
    QVERIFY2(CertificateVault::importData(db.data(), nullptr, "valid.pem", file("test-withkey.pem"), {}, &error),
             qPrintable(error));

    ReportsWidgetCertificates widget;
    widget.resize(980, 420);
    widget.loadSettings(db);

    auto* tree = widget.findChild<QTreeWidget*>();
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 2);
    // soonest expiry first
    QCOMPARE(tree->topLevelItem(0)->text(0), QString("KEEGO Test Expired"));
    QCOMPARE(tree->topLevelItem(0)->text(6), QString("Expired"));
    QCOMPARE(tree->topLevelItem(0)->text(7), QString("No"));
    QCOMPARE(tree->topLevelItem(1)->text(0), QString("KEEGO Test Valid"));
    QCOMPARE(tree->topLevelItem(1)->text(7), QString("Yes")); // PEM carries a private key
    // 2046-01-01 is about 19 years away (about 6 900 to 7 400 days, whatever the current date of the test run)
    const qlonglong daysLeft = tree->topLevelItem(1)->text(6).toLongLong();
    QVERIFY2(daysLeft > 6500 && daysLeft < 7400, qPrintable(QString::number(daysLeft)));
    QVERIFY(tree->topLevelItem(1)->text(3).startsWith("73:C6:15"));
    // the same fingerprint, whole, in lowercase hexadecimal without colons
    const QString hex = tree->topLevelItem(1)->text(4);
    QCOMPARE(hex.size(), 64);
    QVERIFY(hex.startsWith("73c615"));
    QVERIFY(!hex.contains(':'));
    QCOMPARE(hex, hex.toLower());
    // colours: expired red, expiring (within the alert window) orange
    QCOMPARE(tree->topLevelItem(0)->foreground(0).color(), QColor(0xc6, 0x28, 0x28));
    QCOMPARE(tree->topLevelItem(1)->foreground(0).color(), QColor(0xe0, 0x7b, 0x00));

    const auto buttons = widget.findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 6);
    for (auto* b : buttons) {
        if (!b->text().contains("Import")) {
            QVERIFY(!b->isEnabled()); // nothing selected
        } else {
            QVERIFY(b->isEnabled());
        }
    }

    // selecting a row enables the fingerprint button
    tree->setCurrentItem(tree->topLevelItem(1));
    tree->topLevelItem(1)->setSelected(true);
    for (auto* b : buttons) {
        QVERIFY(b->isEnabled()); // import, copy, export, name and description, delete
    }

    const QString dir = qEnvironmentVariable("KEEGO_UI_SHOT_DIR");
    if (!dir.isEmpty()) {
        widget.show();
        QTest::qWait(200);
        QVERIFY(widget.grab().save(dir + "/certificates-report.png"));
    }
}

void TestCertificatesReport::testEmptyDatabase()
{
    auto db = QSharedPointer<Database>::create();
    ReportsWidgetCertificates widget;
    widget.loadSettings(db);
    auto* tree = widget.findChild<QTreeWidget*>();
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 0);
}

#include "TestCertificatesReport.moc"
