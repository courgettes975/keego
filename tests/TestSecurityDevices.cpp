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

#include "core/SecurityDevices.h"

using namespace SecurityDevices;

class TestSecurityDevices : public QObject
{
    Q_OBJECT
private slots:
    void testKnownVendors();
    void testReaderNameInterfaces();
    void testBiometricsFromName();
    void testFirmwareFromBytes();
    void testCapText();
    void testLiveScanIsConsistent();
};

QTEST_GUILESS_MAIN(TestSecurityDevices)

void TestSecurityDevices::testKnownVendors()
{
    QCOMPARE(knownVendor(0x1050), QString("Yubico"));
    QCOMPARE(knownVendor(0x096E), QString("FEITIAN"));
    QCOMPARE(knownVendor(0x20A0), QString("Nitrokey"));
    QVERIFY(knownVendor(0x046D).isEmpty()); // a mouse maker is not a security key maker
    QVERIFY(isKnownSecurityVendor(0x1050));
    QVERIFY(!isKnownSecurityVendor(0));
}

void TestSecurityDevices::testReaderNameInterfaces()
{
    QCOMPARE(interfacesFromReaderName("Yubico YubiKey OTP+FIDO+CCID 0"), QStringList({"OTP", "FIDO", "CCID"}));
    QCOMPARE(interfacesFromReaderName("Yubico YubiKey FIDO+CCID 0"), QStringList({"FIDO", "CCID"}));
    QCOMPARE(interfacesFromReaderName("yubico yubikey otp+fido+ccid"), QStringList({"OTP", "FIDO", "CCID"}));
    QVERIFY(interfacesFromReaderName("Generic Smart Card Reader").isEmpty());
    QVERIFY(interfacesFromReaderName("").isEmpty());
}

void TestSecurityDevices::testBiometricsFromName()
{
    QVERIFY(nameSuggestsBiometrics("FEITIAN BioPass K49 Pro"));
    QVERIFY(nameSuggestsBiometrics("YubiKey Bio - FIDO Edition"));
    QVERIFY(nameSuggestsBiometrics("Fingerprint Security Key"));
    QVERIFY(!nameSuggestsBiometrics("YubiKey OTP+FIDO+CCID"));
    QVERIFY(!nameSuggestsBiometrics("Security Key by Yubico"));
    QVERIFY(!nameSuggestsBiometrics(""));
}

void TestSecurityDevices::testFirmwareFromBytes()
{
    QCOMPARE(firmwareFromBytes(QByteArray("\x05\x04\x03", 3)), QString("5.4.3"));
    QCOMPARE(firmwareFromBytes(QByteArray("\x05\x07\x00", 3)), QString("5.7.0"));
    QVERIFY(firmwareFromBytes(QByteArray("\x00\x04\x03", 3)).isEmpty()); // major 0
    QVERIFY(firmwareFromBytes(QByteArray("\xFF\x04\x03", 3)).isEmpty()); // absurd major
    QVERIFY(firmwareFromBytes(QByteArray("\x05\x04", 2)).isEmpty());
    QVERIFY(firmwareFromBytes({}).isEmpty());
}

void TestSecurityDevices::testCapText()
{
    QVERIFY(!capText(Cap::Present).isEmpty());
    QVERIFY(!capText(Cap::Absent).isEmpty());
    QVERIFY(!capText(Cap::Likely).isEmpty());
    QVERIFY(!capText(Cap::Unknown).isEmpty());
    QVERIFY(capText(Cap::Present) != capText(Cap::Absent));
    QVERIFY(capText(Cap::Likely).contains("not verified")); // a deduction is never presented as a fact
}

// Runs against the real machine (with or without keys plugged in): checks that the scan does not fail and that
// what it returns is coherent. Reads nothing that needs a PIN or a touch.
void TestSecurityDevices::testLiveScanIsConsistent()
{
    const auto keys = scanKeys();
    for (const auto& d : keys) {
        QVERIFY(d.vendorId != 0 || d.productId != 0);
        QVERIFY(!d.name.isEmpty());
        QVERIFY(d.count >= 1);
        QVERIFY(!d.basis.isEmpty());
        // biometrics are "present" only when Windows lists a biometric device on the key, and the basis says so
        if (d.biometrics == Cap::Present) {
            QVERIFY(d.basis.join(' ').contains("biometric device"));
        }
        // the firmware, when given, has the major.minor.patch shape
        if (!d.firmware.isEmpty()) {
            QCOMPARE(d.firmware.count('.'), 2);
        }
    }
    const auto tpm = scanTpm();
#ifdef Q_OS_WIN
    QVERIFY(tpm.checked);
    QVERIFY(!tpm.basis.isEmpty());
    if (tpm.present) {
        QVERIFY(tpm.version == "2.0" || tpm.version == "1.2" || tpm.version.isEmpty());
    }
#endif
    QString error;
    const auto readers = pcscReaders(&error);
    for (const auto& r : readers) {
        QVERIFY(!r.isEmpty());
    }
}

#include "TestSecurityDevices.moc"
