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

#include "SecurityDevices.h"

#include <QCoreApplication>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#ifdef Q_OS_WIN
#include <windows.h>

#include <hidusage.h>
#include <hidpi.h>
#include <hidsdi.h>
#include <setupapi.h>
#include <tbs.h>
#include <winscard.h>
#endif

namespace
{
    QString tr(const char* text)
    {
        return QCoreApplication::translate("SecurityDevices", text);
    }
} // namespace

QString SecurityDevices::knownVendor(quint16 vendorId)
{
    switch (vendorId) {
    case 0x1050:
        return QStringLiteral("Yubico");
    case 0x096E:
        return QStringLiteral("FEITIAN");
    case 0x20A0:
        return QStringLiteral("Nitrokey");
    default:
        return {};
    }
}

bool SecurityDevices::isKnownSecurityVendor(quint16 vendorId)
{
    return !knownVendor(vendorId).isEmpty();
}

QStringList SecurityDevices::interfacesFromReaderName(const QString& readerName)
{
    QStringList result;
    const QString upper = readerName.toUpper();
    for (const char* tag : {"OTP", "FIDO", "U2F", "CCID"}) {
        if (upper.contains(QString::fromLatin1(tag))) {
            result << QString::fromLatin1(tag);
        }
    }
    return result;
}

bool SecurityDevices::nameSuggestsBiometrics(const QString& name)
{
    const QString lower = name.toLower();
    return lower.contains(QLatin1String("biopass")) || lower.contains(QLatin1String("yubikey bio"))
           || lower.contains(QLatin1String("fingerprint")) || lower.contains(QLatin1String("biometric"));
}

QString SecurityDevices::firmwareFromBytes(const QByteArray& three)
{
    if (three.size() != 3) {
        return {};
    }
    const int major = static_cast<quint8>(three[0]);
    if (major == 0 || major > 20) {
        return {};
    }
    return QStringLiteral("%1.%2.%3").arg(major).arg(static_cast<quint8>(three[1])).arg(static_cast<quint8>(three[2]));
}

QString SecurityDevices::capText(Cap cap)
{
    switch (cap) {
    case Cap::Present:
        return tr("yes");
    case Cap::Absent:
        return tr("no");
    case Cap::Likely:
        return tr("probable (from the name, not verified)");
    default:
        return tr("unknown");
    }
}

#ifdef Q_OS_WIN

namespace
{
    // One USB device found through its HID interfaces
    struct HidInfo
    {
        quint16 vid = 0;
        quint16 pid = 0;
        QString product;
        QString manufacturer;
        bool fido = false;
        bool keyboard = false;
        bool opened = false;      // descriptor read through the HID interface itself
        QString description;      // Windows device description ("HID-compliant fido")
    };

    // "\?\hid#vid_096e&pid_086e&mi_01#..." -> 096e / 086e
    bool idsFromPath(const QString& path, quint16* vid, quint16* pid)
    {
        static const QRegularExpression re(QStringLiteral("vid_([0-9a-f]{4})&pid_([0-9a-f]{4})"),
                                           QRegularExpression::CaseInsensitiveOption);
        const auto m = re.match(path);
        if (!m.hasMatch()) {
            return false;
        }
        *vid = static_cast<quint16>(m.captured(1).toUInt(nullptr, 16));
        *pid = static_cast<quint16>(m.captured(2).toUInt(nullptr, 16));
        return true;
    }

    // Biometric devices registered by Windows, as "vid:pid" (a USB key with a fingerprint reader declares one)
    QSet<QString> biometricIds()
    {
        QSet<QString> ids;
        // GUID_DEVCLASS_BIOMETRIC
        static const GUID biometricClass = {0x53D29EF7, 0x377C, 0x4D14, {0x86, 0x4B, 0xEB, 0x3A, 0x85, 0x76, 0x93, 0x59}};
        HDEVINFO set = SetupDiGetClassDevsW(&biometricClass, nullptr, nullptr, DIGCF_PRESENT);
        if (set == INVALID_HANDLE_VALUE) {
            return ids;
        }
        for (DWORD i = 0;; ++i) {
            SP_DEVINFO_DATA data = {};
            data.cbSize = sizeof(data);
            if (!SetupDiEnumDeviceInfo(set, i, &data)) {
                break;
            }
            wchar_t instance[512] = {};
            if (SetupDiGetDeviceInstanceIdW(set, &data, instance, 511, nullptr)) {
                quint16 vid = 0;
                quint16 pid = 0;
                if (idsFromPath(QString::fromWCharArray(instance), &vid, &pid)) {
                    ids.insert(QStringLiteral("%1:%2").arg(vid, 4, 16, QLatin1Char('0')).arg(pid, 4, 16, QLatin1Char('0')));
                }
            }
        }
        SetupDiDestroyDeviceInfoList(set);
        return ids;
    }

    QString hidString(BOOLEAN(__stdcall* getter)(HANDLE, PVOID, ULONG), HANDLE h)
    {
        wchar_t buffer[256] = {};
        if (getter(h, buffer, sizeof(buffer) - sizeof(wchar_t))) {
            return QString::fromWCharArray(buffer).trimmed();
        }
        return {};
    }

    QList<HidInfo> enumerateHid()
    {
        QList<HidInfo> result;
        GUID hidGuid;
        HidD_GetHidGuid(&hidGuid);
        HDEVINFO set = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (set == INVALID_HANDLE_VALUE) {
            return result;
        }

        for (DWORD index = 0;; ++index) {
            SP_DEVICE_INTERFACE_DATA ifData = {};
            ifData.cbSize = sizeof(ifData);
            if (!SetupDiEnumDeviceInterfaces(set, nullptr, &hidGuid, index, &ifData)) {
                break;
            }
            DWORD needed = 0;
            SetupDiGetDeviceInterfaceDetailW(set, &ifData, nullptr, 0, &needed, nullptr);
            if (needed == 0) {
                continue;
            }
            QByteArray buffer(static_cast<int>(needed), '\0');
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            SP_DEVINFO_DATA devInfo = {};
            devInfo.cbSize = sizeof(devInfo);
            if (!SetupDiGetDeviceInterfaceDetailW(set, &ifData, detail, needed, nullptr, &devInfo)) {
                continue;
            }

            // Everything below the next line works without opening the device: Windows refuses to open FIDO
            // interfaces to a normal user, but the path and the device description are always readable.
            HidInfo info;
            if (!idsFromPath(QString::fromWCharArray(detail->DevicePath), &info.vid, &info.pid)) {
                continue;
            }
            wchar_t desc[256] = {};
            if (SetupDiGetDeviceRegistryPropertyW(set, &devInfo, SPDRP_DEVICEDESC, nullptr, reinterpret_cast<PBYTE>(desc), sizeof(desc) - sizeof(wchar_t), nullptr)) {
                info.description = QString::fromWCharArray(desc);
            }
            const QString descLower = info.description.toLower();
            info.fido = descLower.contains(QLatin1String("fido"));
            info.keyboard = descLower.contains(QLatin1String("keyboard")) || descLower.contains(QLatin1String("clavier"));

            // Access 0: only queries the descriptor, allowed without administrator rights, sends nothing to the key
            HANDLE h = CreateFileW(detail->DevicePath,
                                   0,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   nullptr,
                                   OPEN_EXISTING,
                                   0,
                                   nullptr);
            if (h == INVALID_HANDLE_VALUE) {
                result << info; // not openable (normal for FIDO interfaces): keep what the path and description told
                continue;
            }
            HIDD_ATTRIBUTES attrs = {};
            attrs.Size = sizeof(attrs);
            if (HidD_GetAttributes(h, &attrs)) {
                info.opened = true;
                info.product = hidString(HidD_GetProductString, h);
                info.manufacturer = hidString(HidD_GetManufacturerString, h);
                PHIDP_PREPARSED_DATA pre = nullptr;
                if (HidD_GetPreparsedData(h, &pre)) {
                    HIDP_CAPS caps = {};
                    if (HidP_GetCaps(pre, &caps) == HIDP_STATUS_SUCCESS) {
                        info.fido = info.fido || caps.UsagePage == 0xF1D0;
                        info.keyboard = info.keyboard || (caps.UsagePage == 0x01 && caps.Usage == 0x06);
                    }
                    HidD_FreePreparsedData(pre);
                }
            }
            CloseHandle(h);
            result << info;
        }
        SetupDiDestroyDeviceInfoList(set);
        return result;
    }

    struct PivProbe
    {
        bool tried = false;
        bool piv = false;
        QString firmware;
    };

    // SELECT the PIV application (no PIN) and, on a YubiKey, read the firmware version.
    PivProbe probePiv(SCARDCONTEXT context, const QString& reader, bool yubico)
    {
        PivProbe probe;
        SCARDHANDLE card = 0;
        DWORD protocol = 0;
        const std::wstring name = reader.toStdWString();
        if (SCardConnectW(context, name.c_str(), SCARD_SHARE_SHARED, SCARD_PROTOCOL_T0 | SCARD_PROTOCOL_T1, &card, &protocol)
            != SCARD_S_SUCCESS) {
            return probe;
        }
        probe.tried = true;
        const SCARD_IO_REQUEST* pci = protocol == SCARD_PROTOCOL_T1 ? SCARD_PCI_T1 : SCARD_PCI_T0;

        static const BYTE selectPiv[] = {0x00, 0xA4, 0x04, 0x00, 0x0B, 0xA0, 0x00, 0x00, 0x03, 0x08, 0x00, 0x00, 0x10, 0x00, 0x01, 0x00};
        BYTE answer[258] = {};
        DWORD len = sizeof(answer);
        if (SCardTransmit(card, pci, selectPiv, sizeof(selectPiv), nullptr, answer, &len) == SCARD_S_SUCCESS && len >= 2
            && answer[len - 2] == 0x90 && answer[len - 1] == 0x00) {
            probe.piv = true;
            if (yubico) {
                // YubiKey extension of the PIV application: GET VERSION
                static const BYTE getVersion[] = {0x00, 0xFD, 0x00, 0x00, 0x00};
                len = sizeof(answer);
                if (SCardTransmit(card, pci, getVersion, sizeof(getVersion), nullptr, answer, &len) == SCARD_S_SUCCESS
                    && len == 5 && answer[3] == 0x90 && answer[4] == 0x00) {
                    probe.firmware = SecurityDevices::firmwareFromBytes(
                        QByteArray(reinterpret_cast<const char*>(answer), 3));
                }
            }
        }
        SCardDisconnect(card, SCARD_LEAVE_CARD);
        return probe;
    }
} // namespace

QStringList SecurityDevices::pcscReaders(QString* error)
{
    QStringList readers;
    SCARDCONTEXT context = 0;
    LONG rc = SCardEstablishContext(SCARD_SCOPE_USER, nullptr, nullptr, &context);
    if (rc != SCARD_S_SUCCESS) {
        if (error) {
            *error = tr("The smart card service is not available.");
        }
        return readers;
    }
    DWORD size = SCARD_AUTOALLOCATE;
    LPWSTR list = nullptr;
    rc = SCardListReadersW(context, nullptr, reinterpret_cast<LPWSTR>(&list), &size);
    if (rc == SCARD_S_SUCCESS && list) {
        for (const wchar_t* p = list; *p; p += wcslen(p) + 1) {
            readers << QString::fromWCharArray(p);
        }
        SCardFreeMemory(context, list);
    } else if (rc != SCARD_E_NO_READERS_AVAILABLE && error) {
        *error = tr("The list of smart card readers cannot be read.");
    }
    SCardReleaseContext(context);
    return readers;
}

QList<SecurityDevices::Device> SecurityDevices::scanKeys()
{
    QMap<QString, Device> devices; // key: vendor:product
    const auto hid = enumerateHid();
    const auto biometric = biometricIds();

    for (const auto& h : hid) {
        // keep only security keys: a FIDO interface, or an interface of a known security key maker
        if (!h.fido && !isKnownSecurityVendor(h.vid)) {
            continue;
        }
        const QString key = QStringLiteral("%1:%2").arg(h.vid, 4, 16, QLatin1Char('0')).arg(h.pid, 4, 16, QLatin1Char('0'));
        auto& d = devices[key];
        if (d.vendorId == 0) {
            d.vendorId = h.vid;
            d.productId = h.pid;
            d.vendor = knownVendor(h.vid).isEmpty() ? h.manufacturer : knownVendor(h.vid);
            d.name = !h.product.isEmpty() ? h.product
                                          : (d.vendor.isEmpty() ? tr("Security key") : tr("%1 security key").arg(d.vendor));
            d.fido = Cap::Absent;
            d.otp = Cap::Absent;
        }
        if (h.fido) {
            d.fido = Cap::Present;
        }
        if (h.keyboard && h.vid == 0x1050) {
            d.otp = Cap::Present;
        }
    }

    // count identical keys: one HID FIDO interface per key
    QMap<QString, int> fidoInterfaces;
    for (const auto& h : hid) {
        if (h.fido) {
            fidoInterfaces[QStringLiteral("%1:%2").arg(h.vid, 4, 16, QLatin1Char('0')).arg(h.pid, 4, 16, QLatin1Char('0'))]++;
        }
    }

    // PC/SC readers: PIV and, for Yubico, the interfaces announced in the reader name
    QString pcscError;
    const auto readers = pcscReaders(&pcscError);
    SCARDCONTEXT context = 0;
    const bool haveContext = SCardEstablishContext(SCARD_SCOPE_USER, nullptr, nullptr, &context) == SCARD_S_SUCCESS;
    for (const QString& reader : readers) {
        const QString lower = reader.toLower();
        Device* match = nullptr;
        for (auto& d : devices) {
            const QString v = d.vendor.toLower();
            if ((!v.isEmpty() && lower.contains(v)) || (d.vendorId == 0x096E && lower.contains(QLatin1String("ft")))
                || (d.vendorId == 0x1050 && lower.contains(QLatin1String("yubikey")))) {
                match = &d;
                break;
            }
        }
        if (!match) {
            continue;
        }
        match->readers << reader;
        if (match->piv == Cap::Unknown) {
            match->piv = Cap::Absent;
        }
        if (haveContext) {
            const auto probe = probePiv(context, reader, match->vendorId == 0x1050);
            if (probe.piv) {
                match->piv = Cap::Present;
                match->basis << tr("PIV: the PIV application answers (reader %1).").arg(reader);
            }
            if (!probe.firmware.isEmpty()) {
                match->firmware = probe.firmware;
                match->name = tr("YubiKey (firmware %1)").arg(probe.firmware);
                if (probe.firmware.startsWith(QLatin1String("5."))) {
                    match->name = tr("YubiKey 5 series (firmware %1)").arg(probe.firmware);
                }
            }
        }
        if (match->vendorId == 0x1050 && interfacesFromReaderName(reader).contains(QLatin1String("OTP"))) {
            match->otp = Cap::Present;
        }
    }
    if (haveContext) {
        SCardReleaseContext(context);
    }

    QList<Device> result;
    for (auto it = devices.begin(); it != devices.end(); ++it) {
        Device d = it.value();
        d.count = qMax(1, fidoInterfaces.value(it.key(), 1));
        if (d.piv == Cap::Unknown) {
            d.piv = readers.isEmpty() ? Cap::Unknown : Cap::Absent;
        }
        const QString id = it.key();
        if (biometric.contains(id)) {
            d.biometrics = Cap::Present;
            d.basis << tr("Biometrics: Windows lists a biometric device on this USB key (its presence is proven, "
                          "not that fingerprints are enrolled).");
        } else if (nameSuggestsBiometrics(d.name)) {
            d.biometrics = Cap::Likely;
        }
        d.basis.prepend(tr("FIDO: HID interface of usage page F1D0 %1.").arg(d.fido == Cap::Present ? tr("present") : tr("absent")));
        if (d.vendorId == 0x1050) {
            d.basis << tr("OTP: keyboard interface or reader name of a Yubico key.");
        }
        if (d.biometrics != Cap::Present) {
            d.basis << tr("Biometrics are not verified (no administrator access to the key).");
        }
        result << d;
    }
    return result;
}

SecurityDevices::TpmInfo SecurityDevices::scanTpm()
{
    TpmInfo info;
    info.checked = true;
    TPM_DEVICE_INFO tpm = {};
    const TBS_RESULT rc = Tbsi_GetDeviceInfo(sizeof(tpm), &tpm);
    if (rc == TBS_SUCCESS) {
        info.present = true;
        info.version = tpm.tpmVersion == TPM_VERSION_20 ? QStringLiteral("2.0")
                                                       : (tpm.tpmVersion == TPM_VERSION_12 ? QStringLiteral("1.2") : QString());
        info.basis = tr("TPM Base Services: device information.");
    } else {
        info.basis = tr("TPM Base Services: no TPM reported (code 0x%1).").arg(static_cast<quint32>(rc), 0, 16);
    }
    return info;
}

#else // not Windows: nothing to detect

QStringList SecurityDevices::pcscReaders(QString* error)
{
    if (error) {
        *error = tr("Not supported on this system.");
    }
    return {};
}
QList<SecurityDevices::Device> SecurityDevices::scanKeys()
{
    return {};
}
SecurityDevices::TpmInfo SecurityDevices::scanTpm()
{
    return {};
}

#endif
