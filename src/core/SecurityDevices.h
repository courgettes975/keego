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

#ifndef KEEGO_SECURITYDEVICES_H
#define KEEGO_SECURITYDEVICES_H

#include <QList>
#include <QString>
#include <QStringList>

/**
 * Detection of the security devices of this computer: USB security keys (YubiKey, Feitian, Nitrokey...), the
 * TPM. Read-only, local, no network, no PIN, no touch. Windows only (empty result elsewhere).
 *
 * How each capability is determined (and its limits) is part of the result (`basis`), because several of them
 * cannot be proven without administrator rights:
 *  - FIDO: a HID interface of usage page 0xF1D0 is present (CTAP). Whether the key speaks FIDO2 (CTAP2) or only
 *    U2F is NOT checked: Windows only lets an elevated process talk to FIDO HID devices.
 *  - PIV: the PIV application answers SELECT through the PC/SC service (no PIN).
 *  - OTP: the key exposes a keyboard interface and the vendor is a known one (Yubico): the OTP interface.
 *  - Biometrics: never proven. "Likely" when the product name says so (e.g. contains "Bio").
 */
namespace SecurityDevices
{
    enum class Cap
    {
        Present,
        Absent,
        Likely,  // deduced from the name only
        Unknown
    };

    struct Device
    {
        QString name;          // "YubiKey (firmware 5.4.3)", "FEITIAN ..." or the USB product string
        QString vendor;        // "Yubico", "FEITIAN", or the manufacturer string
        quint16 vendorId = 0;
        quint16 productId = 0;
        int count = 1;         // identical keys (same vendor and product) are listed once
        Cap fido = Cap::Unknown;
        Cap piv = Cap::Unknown;
        Cap otp = Cap::Unknown;
        Cap biometrics = Cap::Unknown;
        QStringList readers;   // PC/SC readers of this key
        QString firmware;      // when the key reports it (YubiKey PIV)
        QStringList basis;     // how each result was obtained
    };

    struct TpmInfo
    {
        bool checked = false;
        bool present = false;
        QString version;       // "2.0", "1.2"
        QString basis;
    };

    /** USB security keys (grouped by vendor and product). */
    QList<Device> scanKeys();
    TpmInfo scanTpm();

    /** PC/SC readers visible to the system (also card readers that are not security keys). */
    QStringList pcscReaders(QString* error = nullptr);

    // --- pure helpers (tested) ---
    /** Vendor name for a USB vendor ID of a well-known security key maker, or an empty string. */
    QString knownVendor(quint16 vendorId);
    bool isKnownSecurityVendor(quint16 vendorId);
    /** Interfaces announced by a Yubico PC/SC reader name ("Yubico YubiKey OTP+FIDO+CCID 0"). */
    QStringList interfacesFromReaderName(const QString& readerName);
    /** "Likely biometric" from a product name. */
    bool nameSuggestsBiometrics(const QString& name);
    /** "5.4.3" from the 3 bytes of a YubiKey GET VERSION answer; empty if invalid. */
    QString firmwareFromBytes(const QByteArray& three);
    QString capText(Cap cap);
} // namespace SecurityDevices

#endif // KEEGO_SECURITYDEVICES_H
