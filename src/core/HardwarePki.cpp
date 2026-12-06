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

#include "HardwarePki.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/EntryAttributes.h"
#include "core/Group.h"
#include "core/SecurityDevices.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <algorithm>
#include <zlib.h>

#ifdef Q_OS_WIN
#include <windows.h>

#include <softpub.h>
#include <wintrust.h>
#include <winscard.h>

// PKCS #11 (public domain header shipped with Botan). Cryptoki structures are packed to 1 byte on Windows.
#pragma pack(push, cryptoki, 1)
#include <botan/pkcs11.h>
#pragma pack(pop, cryptoki)
#endif

namespace
{
    QString tr(const char* text)
    {
        return QCoreApplication::translate("HardwarePki", text);
    }

    constexpr int MaxCertificateSize = 64 * 1024;
    constexpr int MaxCertificatesPerToken = 256;

    // BER-TLV element with a one byte tag and a definite length of up to 3 bytes
    bool readTlv(const QByteArray& data, int* pos, int* tag, QByteArray* value)
    {
        if (*pos + 2 > data.size()) {
            return false;
        }
        *tag = static_cast<quint8>(data[(*pos)++]);
        int length = static_cast<quint8>(data[(*pos)++]);
        if (length >= 0x80) {
            const int count = length & 0x7F;
            if (count < 1 || count > 3 || *pos + count > data.size()) {
                return false;
            }
            length = 0;
            for (int i = 0; i < count; ++i) {
                length = (length << 8) | static_cast<quint8>(data[(*pos)++]);
            }
        }
        if (length < 0 || *pos + length > data.size()) {
            return false;
        }
        *value = data.mid(*pos, length);
        *pos += length;
        return true;
    }

    bool gunzip(const QByteArray& input, QByteArray* output)
    {
        z_stream stream = {};
        if (inflateInit2(&stream, 15 + 16) != Z_OK) { // 16: gzip header
            return false;
        }
        stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
        stream.avail_in = static_cast<uInt>(input.size());
        output->clear();
        char buffer[4096];
        int rc = Z_OK;
        do {
            stream.next_out = reinterpret_cast<Bytef*>(buffer);
            stream.avail_out = sizeof(buffer);
            rc = inflate(&stream, Z_NO_FLUSH);
            if ((rc != Z_OK && rc != Z_STREAM_END) || output->size() > MaxCertificateSize) {
                inflateEnd(&stream);
                return false;
            }
            output->append(buffer, static_cast<int>(sizeof(buffer) - stream.avail_out));
        } while (rc != Z_STREAM_END);
        inflateEnd(&stream);
        return true;
    }

    QString isoUtc(const QDateTime& dt)
    {
        return dt.toUTC().toString(Qt::ISODate);
    }

    QDateTime fromIso(const QString& s)
    {
        return QDateTime::fromString(s, Qt::ISODate).toUTC();
    }

    Group* pkiGroup(Database* db)
    {
        const QString name = tr("Hardware certificates");
        auto* root = db->rootGroup();
        if (auto* existing = root->findChildByName(name)) {
            return existing;
        }
        auto* group = new Group();
        group->setUuid(QUuid::createUuid());
        group->setName(name);
        group->setParent(root);
        return group;
    }

    QString attachmentName(const CertificateInfo& info)
    {
        QString id = info.sha256;
        id.remove(QLatin1Char(':'));
        return QStringLiteral("pki-%1.cer").arg(id.left(8).toLower());
    }
} // namespace

// ------------------------------------------------------------------------------------------ pure helpers

QStringList HardwarePki::pivSlots()
{
    QStringList list = {QStringLiteral("9A"), QStringLiteral("9C"), QStringLiteral("9D"), QStringLiteral("9E")};
    for (int i = 0x82; i <= 0x95; ++i) {
        list << QString::number(i, 16).toUpper();
    }
    return list;
}

quint32 HardwarePki::pivObjectId(const QString& slot)
{
    const QString s = slot.toUpper();
    if (s == QLatin1String("9A")) {
        return 0x5FC105;
    }
    if (s == QLatin1String("9C")) {
        return 0x5FC10A;
    }
    if (s == QLatin1String("9D")) {
        return 0x5FC10B;
    }
    if (s == QLatin1String("9E")) {
        return 0x5FC101;
    }
    bool ok = false;
    const uint value = s.toUInt(&ok, 16);
    if (ok && value >= 0x82 && value <= 0x95) {
        return 0x5FC10D + (value - 0x82); // retired key management slots 82..95
    }
    return 0;
}

QString HardwarePki::pivSlotName(const QString& slot)
{
    const QString s = slot.toUpper();
    if (s == QLatin1String("9A")) {
        return tr("PIV authentication");
    }
    if (s == QLatin1String("9C")) {
        return tr("Digital signature");
    }
    if (s == QLatin1String("9D")) {
        return tr("Key management");
    }
    if (s == QLatin1String("9E")) {
        return tr("Card authentication");
    }
    if (pivObjectId(s) != 0) {
        return tr("Retired key management");
    }
    return {};
}

QByteArray HardwarePki::pivGetDataApdu(quint32 objectId)
{
    QByteArray apdu;
    apdu.append(char(0x00)).append(char(0xCB)).append(char(0x3F)).append(char(0xFF));
    apdu.append(char(0x05)); // Lc
    apdu.append(char(0x5C)).append(char(0x03));
    apdu.append(char((objectId >> 16) & 0xFF)).append(char((objectId >> 8) & 0xFF)).append(char(objectId & 0xFF));
    apdu.append(char(0x00)); // Le
    return apdu;
}

bool HardwarePki::parsePivCertificateObject(const QByteArray& object, QByteArray* der, QString* error)
{
    auto fail = [&](const QString& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    int pos = 0;
    int tag = 0;
    QByteArray body;
    if (!readTlv(object, &pos, &tag, &body) || tag != 0x53) {
        return fail(tr("Not a PIV certificate object."));
    }

    QByteArray certificate;
    QByteArray certInfo;
    int inner = 0;
    while (inner < body.size()) {
        QByteArray value;
        if (!readTlv(body, &inner, &tag, &value)) {
            return fail(tr("The PIV certificate object is malformed."));
        }
        if (tag == 0x70) {
            certificate = value;
        } else if (tag == 0x71) {
            certInfo = value;
        }
    }
    if (certificate.isEmpty()) {
        return fail(tr("The PIV certificate object holds no certificate."));
    }
    // CertInfo bits 1-2: 1 = the certificate is gzip compressed
    if (certInfo.size() == 1 && (static_cast<quint8>(certInfo[0]) & 0x03) == 0x01) {
        QByteArray plain;
        if (!gunzip(certificate, &plain)) {
            return fail(tr("The compressed PIV certificate cannot be decompressed."));
        }
        certificate = plain;
    }
    if (der) {
        *der = certificate;
    }
    return true;
}

QString HardwarePki::pkcs11String(const char* data, int size)
{
    return QString::fromUtf8(data, size).remove(QChar(0)).trimmed();
}

bool HardwarePki::certificateFromDer(const QByteArray& der, Certificate* out, QString* error)
{
    QString parseError;
    const auto list = CertificateParser::parse(der, QString(), &parseError);
    const CertificateInfo* info = CertificateParser::primary(list);
    if (!info || list.size() != 1) {
        if (error) {
            *error = parseError.isEmpty() ? tr("The data is not a single X.509 certificate.") : parseError;
        }
        return false;
    }
    if (out) {
        // the parsed certificate only, never the raw device container (PEM text, PKCS#7 bundle, extra blocks)
        out->der = info->der;
        out->info = *info;
    }
    return true;
}

QString HardwarePki::signatureText(const QString& state)
{
    if (state == QLatin1String("signed")) {
        return tr("signed (Authenticode, valid on this computer)");
    }
    if (state == QLatin1String("unsigned")) {
        return tr("no embedded signature");
    }
    if (state == QLatin1String("untrusted")) {
        return tr("signature present but not trusted or damaged");
    }
    return tr("not checked");
}

// ------------------------------------------------------------------------------------------ association

QString HardwarePki::markerAttribute()
{
    return QStringLiteral("KEEGO.PKI");
}

QString HardwarePki::attribute(const char* name)
{
    return QStringLiteral("KEEGO.PKI.") + QString::fromLatin1(name);
}

bool HardwarePki::isAssociated(const Entry* entry)
{
    return entry && entry->attributes()->value(markerAttribute()) == QLatin1String("1");
}

QList<HardwarePki::Association> HardwarePki::associations(const Database* db)
{
    QList<Association> result;
    if (!db || !db->rootGroup()) {
        return result;
    }
    for (Entry* entry : db->rootGroup()->entriesRecursive(false)) {
        if (!isAssociated(entry) || entry->isRecycled()) {
            continue;
        }
        const auto* a = entry->attributes();
        Association item;
        item.entry = entry;
        item.kind = a->value(attribute("Kind"));
        item.tokenLabel = a->value(attribute("TokenLabel"));
        item.tokenSerial = a->value(attribute("TokenSerial"));
        item.location = a->value(attribute("Location"));
        item.modulePath = a->value(attribute("Module"));
        item.keyId = a->value(attribute("KeyId"));
        item.info.subject = a->value(attribute("Subject"));
        item.info.issuer = a->value(attribute("Issuer"));
        item.info.serialNumber = a->value(attribute("Serial"));
        item.info.sha256 = a->value(attribute("SHA256"));
        item.info.notBefore = fromIso(a->value(attribute("NotBefore")));
        item.info.notAfter = fromIso(a->value(attribute("NotAfter")));
        item.info.format = item.kind;
        item.info.commonName = entry->title();
        if (item.info.isValid()) {
            result << item;
        }
    }
    std::sort(result.begin(), result.end(), [](const Association& x, const Association& y) {
        return x.info.notAfter < y.info.notAfter;
    });
    return result;
}

Entry* HardwarePki::associate(Database* db,
                              Entry* existing,
                              const Token& token,
                              const Certificate& certificate,
                              bool replace,
                              QString* error)
{
    auto fail = [&](const QString& message) -> Entry* {
        if (error) {
            *error = message;
        }
        return nullptr;
    };
    if (!db || !db->rootGroup()) {
        return fail(tr("No database."));
    }
    const CertificateInfo& info = certificate.info;
    if (!info.isValid() || certificate.der.isEmpty()) {
        return fail(tr("No certificate to associate."));
    }

    Entry* entry = existing;
    if (entry) {
        if (isAssociated(entry)) {
            const QString current = entry->attributes()->value(attribute("SHA256"));
            if (current == info.sha256) {
                return entry; // already associated with this very certificate: nothing to change
            }
            if (!replace) {
                return fail(tr("This entry is already associated with another certificate."));
            }
        }
        entry->beginUpdate(); // keeps the previous state in the entry history
    } else {
        for (const auto& item : associations(db)) {
            if (item.info.sha256 == info.sha256) {
                return fail(tr("This certificate is already associated with an entry."));
            }
        }
        entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setGroup(pkiGroup(db));
        entry->setTitle(!info.commonName.isEmpty() ? info.commonName
                                                   : (!certificate.label.isEmpty() ? certificate.label : tr("Certificate")));
        entry->setTags(QStringLiteral("pki"));
        entry->setExpires(true);
        entry->setExpiryTime(info.notAfter);
    }

    // Public data only. No PIN, no private key: neither is ever read by KEEGO.
    auto* attrs = entry->attributes();
    attrs->set(markerAttribute(), QStringLiteral("1"));
    attrs->set(attribute("Kind"), token.kind);
    attrs->set(attribute("TokenLabel"), token.label);
    attrs->set(attribute("TokenSerial"), token.serial);
    attrs->set(attribute("TokenModel"), token.model);
    attrs->set(attribute("Location"), token.location);
    attrs->set(attribute("Module"), token.modulePath);
    attrs->set(attribute("Source"), certificate.source);
    attrs->set(attribute("KeyId"), certificate.keyId);
    attrs->set(attribute("Subject"), info.subject);
    attrs->set(attribute("Issuer"), info.issuer);
    attrs->set(attribute("Serial"), info.serialNumber);
    attrs->set(attribute("SHA256"), info.sha256);
    attrs->set(attribute("NotBefore"), isoUtc(info.notBefore));
    attrs->set(attribute("NotAfter"), isoUtc(info.notAfter));
    entry->attachments()->set(attachmentName(info), certificate.der); // the public certificate

    if (existing) {
        entry->endUpdate();
    }
    return entry;
}

#ifdef Q_OS_WIN

// ------------------------------------------------------------------------------------------ PIV (PC/SC)

namespace
{
    // Sends an APDU and follows "61 xx" (more data) with GET RESPONSE. False if the transmission itself failed.
    bool transmit(SCARDHANDLE card, const SCARD_IO_REQUEST* pci, const QByteArray& command, QByteArray* data, quint16* sw)
    {
        data->clear();
        QByteArray current = command;
        for (int round = 0; round < 64; ++round) {
            BYTE answer[512] = {};
            DWORD length = sizeof(answer);
            if (SCardTransmit(card,
                              pci,
                              reinterpret_cast<const BYTE*>(current.constData()),
                              static_cast<DWORD>(current.size()),
                              nullptr,
                              answer,
                              &length)
                    != SCARD_S_SUCCESS
                || length < 2) {
                return false;
            }
            data->append(reinterpret_cast<const char*>(answer), static_cast<int>(length) - 2);
            const BYTE sw1 = answer[length - 2];
            const BYTE sw2 = answer[length - 1];
            if (sw1 == 0x61) {
                current = QByteArray::fromHex("00C00000");
                current.append(static_cast<char>(sw2)); // 0 means 256
                continue;
            }
            *sw = static_cast<quint16>((sw1 << 8) | sw2);
            return true;
        }
        return false;
    }

    QString swText(quint16 sw)
    {
        return QStringLiteral("%1").arg(sw, 4, 16, QLatin1Char('0')).toUpper();
    }
} // namespace

HardwarePki::PivResult HardwarePki::scanPiv()
{
    PivResult result;
    QString readersError;
    const QStringList readers = SecurityDevices::pcscReaders(&readersError);
    if (!readersError.isEmpty()) {
        result.error = readersError;
        return result;
    }
    if (readers.isEmpty()) {
        result.log << tr("No smart card reader found.");
        return result;
    }

    SCARDCONTEXT context = 0;
    if (SCardEstablishContext(SCARD_SCOPE_USER, nullptr, nullptr, &context) != SCARD_S_SUCCESS) {
        result.error = tr("The smart card service is not available.");
        return result;
    }

    // SELECT of the PIV application (AID A0 00 00 03 08 00 00 10 00 01 00)
    const QByteArray select = QByteArray::fromHex("00A404000BA000000308000010000100");

    for (const QString& reader : readers) {
        Token token;
        token.kind = QStringLiteral("PIV");
        token.location = reader;
        token.label = reader;

        SCARDHANDLE card = 0;
        DWORD protocol = 0;
        const std::wstring name = reader.toStdWString();
        const LONG rc = SCardConnectW(
            context, name.c_str(), SCARD_SHARE_SHARED, SCARD_PROTOCOL_T0 | SCARD_PROTOCOL_T1, &card, &protocol);
        if (rc != SCARD_S_SUCCESS) {
            if (rc == static_cast<LONG>(SCARD_E_SHARING_VIOLATION)) {
                token.note = tr("The card is in exclusive use by another application.");
            } else if (rc == static_cast<LONG>(SCARD_E_NO_SMARTCARD) || rc == static_cast<LONG>(SCARD_W_REMOVED_CARD)
                       || rc == static_cast<LONG>(SCARD_E_UNKNOWN_CARD)) {
                token.note = tr("No card in this reader, or the card is not recognised.");
            } else {
                token.note = tr("The card cannot be opened (code 0x%1).").arg(static_cast<quint32>(rc), 0, 16);
            }
            result.tokens << token;
            continue;
        }
        const SCARD_IO_REQUEST* pci = protocol == SCARD_PROTOCOL_T1 ? SCARD_PCI_T1 : SCARD_PCI_T0;

        QByteArray data;
        quint16 sw = 0;
        if (!transmit(card, pci, select, &data, &sw) || sw != 0x9000) {
            token.note = tr("No PIV application on this card.");
            result.log << tr("%1: SELECT PIV answered %2.").arg(reader, swText(sw));
            SCardDisconnect(card, SCARD_LEAVE_CARD);
            result.tokens << token;
            continue;
        }

        for (const QString& slot : pivSlots()) {
            if (!transmit(card, pci, pivGetDataApdu(pivObjectId(slot)), &data, &sw)) {
                result.log << tr("%1: slot %2: transmission failed.").arg(reader, slot);
                continue;
            }
            if (sw == 0x6A82 || sw == 0x6A80) {
                continue; // empty slot
            }
            if (sw == 0x6982) {
                result.log << tr("%1: slot %2 asks for a PIN: not read (KEEGO never sends a PIN).").arg(reader, slot);
                continue;
            }
            if (sw != 0x9000) {
                result.log << tr("%1: slot %2 answered %3.").arg(reader, slot, swText(sw));
                continue;
            }
            Certificate certificate;
            QByteArray der;
            QString error;
            if (!parsePivCertificateObject(data, &der, &error) || !certificateFromDer(der, &certificate, &error)) {
                result.log << tr("%1: slot %2: %3").arg(reader, slot, error);
                continue;
            }
            certificate.source = QStringLiteral("PIV %1").arg(slot);
            certificate.slotName = pivSlotName(slot);
            certificate.keyId = slot;
            certificate.info.format = QStringLiteral("PIV");
            token.certificates << certificate;
        }
        SCardDisconnect(card, SCARD_LEAVE_CARD);

        if (token.certificates.isEmpty()) {
            token.note = tr("PIV application present, but no readable certificate in the standard slots.");
        }
        result.tokens << token;
    }
    SCardReleaseContext(context);
    return result;
}

// ------------------------------------------------------------------------------------------ PKCS#11

namespace
{
    bool getAttribute(CK_FUNCTION_LIST* f,
                      CK_SESSION_HANDLE session,
                      CK_OBJECT_HANDLE object,
                      CK_ATTRIBUTE_TYPE type,
                      QByteArray* out,
                      CK_ULONG maxLength)
    {
        CK_ATTRIBUTE attribute = {type, nullptr, 0};
        if (f->C_GetAttributeValue(session, object, &attribute, 1) != CKR_OK
            || attribute.ulValueLen == CK_UNAVAILABLE_INFORMATION || attribute.ulValueLen > maxLength) {
            return false;
        }
        out->resize(static_cast<int>(attribute.ulValueLen));
        if (attribute.ulValueLen == 0) {
            return true;
        }
        attribute.pValue = out->data();
        if (f->C_GetAttributeValue(session, object, &attribute, 1) != CKR_OK) {
            return false;
        }
        out->resize(static_cast<int>(attribute.ulValueLen));
        return true;
    }

    QStringList tokenFlags(CK_FLAGS flags)
    {
        QStringList list;
        list << ((flags & CKF_TOKEN_INITIALIZED) ? tr("token initialised") : tr("token not initialised"));
        list << ((flags & CKF_USER_PIN_INITIALIZED) ? tr("user PIN set") : tr("user PIN not set"));
        if (flags & CKF_LOGIN_REQUIRED) {
            list << tr("login required for private objects");
        }
        if (flags & CKF_PROTECTED_AUTHENTICATION_PATH) {
            list << tr("PIN entered on the device or reader");
        }
        if (flags & CKF_USER_PIN_COUNT_LOW) {
            list << tr("PIN: few tries left");
        }
        if (flags & CKF_USER_PIN_FINAL_TRY) {
            list << tr("PIN: LAST TRY");
        }
        if (flags & CKF_USER_PIN_LOCKED) {
            list << tr("PIN: LOCKED");
        }
        if (flags & CKF_WRITE_PROTECTED) {
            list << tr("write protected");
        }
        return list;
    }

    QString versionText(const CK_VERSION& v)
    {
        return QStringLiteral("%1.%2").arg(v.major).arg(v.minor);
    }
} // namespace

QString HardwarePki::signatureState(const QString& path)
{
    const std::wstring wide = QDir::toNativeSeparators(path).toStdWString();
    WINTRUST_FILE_INFO file = {};
    file.cbStruct = sizeof(file);
    file.pcwszFilePath = wide.c_str();

    WINTRUST_DATA data = {};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE; // no network access
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL | WTD_REVOCATION_CHECK_NONE;

    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG rc = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);

    if (rc == 0) {
        return QStringLiteral("signed");
    }
    if (static_cast<quint32>(rc) == static_cast<quint32>(TRUST_E_NOSIGNATURE)) {
        return QStringLiteral("unsigned");
    }
    return QStringLiteral("untrusted");
}

QStringList HardwarePki::candidateModules()
{
    QStringList roots;
    for (const char* variable : {"ProgramFiles", "ProgramW6432"}) {
        const QString value = qEnvironmentVariable(variable);
        if (!value.isEmpty() && !roots.contains(value, Qt::CaseInsensitive)) {
            roots << value;
        }
    }
    const QString windows = qEnvironmentVariable("SystemRoot");

    QStringList candidates;
    for (const QString& root : roots) {
        candidates << root + QStringLiteral("/OpenSC Project/OpenSC/pkcs11/opensc-pkcs11.dll")
                   << root + QStringLiteral("/OpenSC Project/OpenSC/pkcs11/onepin-opensc-pkcs11.dll")
                   << root + QStringLiteral("/Yubico/Yubico PIV Tool/bin/libykcs11.dll");
    }
    if (!windows.isEmpty()) {
        candidates << windows + QStringLiteral("/System32/opensc-pkcs11.dll");
    }

    QStringList existing;
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            const QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
            if (!existing.contains(native, Qt::CaseInsensitive)) {
                existing << native;
            }
        }
    }
    return existing;
}

HardwarePki::Pkcs11Result HardwarePki::scanPkcs11(const QString& modulePath)
{
    Pkcs11Result result;
    result.module.path = modulePath;
    result.module.signature = signatureState(modulePath);

    if (!QFileInfo(modulePath).isFile()) {
        result.error = tr("The module file does not exist.");
        return result;
    }

    QLibrary library(modulePath);
    if (!library.load()) {
        // typical: a 32-bit module in this 64-bit application, or a missing dependency
        result.error = tr("The module cannot be loaded: %1").arg(library.errorString());
        return result;
    }
    auto getFunctionList = reinterpret_cast<CK_C_GetFunctionList>(library.resolve("C_GetFunctionList"));
    if (!getFunctionList) {
        result.error = tr("This file is not a PKCS#11 module (no C_GetFunctionList).");
        return result;
    }
    CK_FUNCTION_LIST* f = nullptr;
    if (getFunctionList(&f) != CKR_OK || !f) {
        result.error = tr("The module did not provide its function list.");
        return result;
    }
    if (!f->C_Initialize || !f->C_Finalize || !f->C_GetSlotList || !f->C_GetSlotInfo || !f->C_GetTokenInfo
        || !f->C_OpenSession || !f->C_CloseSession || !f->C_FindObjectsInit || !f->C_FindObjects
        || !f->C_FindObjectsFinal || !f->C_GetAttributeValue) {
        result.error = tr("The module does not implement the functions needed to read certificates.");
        return result;
    }

    const CK_RV initRv = f->C_Initialize(nullptr);
    if (initRv != CKR_OK && initRv != CKR_CRYPTOKI_ALREADY_INITIALIZED) {
        result.error = tr("The module refused to initialise (error 0x%1).").arg(static_cast<quint32>(initRv), 0, 16);
        return result;
    }

    if (f->C_GetInfo) {
        CK_INFO info = {};
        if (f->C_GetInfo(&info) == CKR_OK) {
            result.module.manufacturer = pkcs11String(reinterpret_cast<const char*>(info.manufacturerID), sizeof(info.manufacturerID));
            result.module.description =
                pkcs11String(reinterpret_cast<const char*>(info.libraryDescription), sizeof(info.libraryDescription));
            result.module.cryptokiVersion = versionText(info.cryptokiVersion);
            result.module.libraryVersion = versionText(info.libraryVersion);
        }
    }

    CK_ULONG slotCount = 0;
    CK_RV rv = f->C_GetSlotList(CK_TRUE, nullptr, &slotCount); // only slots with a token
    if (rv != CKR_OK) {
        result.error = tr("The list of slots cannot be read (error 0x%1).").arg(static_cast<quint32>(rv), 0, 16);
        f->C_Finalize(nullptr);
        return result;
    }
    QList<CK_SLOT_ID> slotIds(static_cast<int>(slotCount));
    if (slotCount > 0) {
        rv = f->C_GetSlotList(CK_TRUE, slotIds.data(), &slotCount);
        if (rv != CKR_OK) {
            result.error = tr("The list of slots cannot be read (error 0x%1).").arg(static_cast<quint32>(rv), 0, 16);
            f->C_Finalize(nullptr);
            return result;
        }
        slotIds.resize(static_cast<int>(slotCount));
    }
    result.log << QCoreApplication::translate("HardwarePki", "%n slot(s) with a token.", "", static_cast<int>(slotCount));

    for (const CK_SLOT_ID slot : slotIds) {
        Token token;
        token.kind = QStringLiteral("PKCS#11");
        token.modulePath = modulePath;
        token.location = tr("slot %1").arg(static_cast<quint32>(slot));

        CK_SLOT_INFO slotInfo = {};
        if (f->C_GetSlotInfo(slot, &slotInfo) == CKR_OK) {
            const QString description = pkcs11String(reinterpret_cast<const char*>(slotInfo.slotDescription),
                                                     sizeof(slotInfo.slotDescription));
            if (!description.isEmpty()) {
                token.location = QStringLiteral("%1 (%2)").arg(description, token.location);
            }
        }
        CK_TOKEN_INFO tokenInfo = {};
        rv = f->C_GetTokenInfo(slot, &tokenInfo);
        if (rv != CKR_OK) {
            token.note = tr("The token information cannot be read (error 0x%1).").arg(static_cast<quint32>(rv), 0, 16);
            result.tokens << token;
            continue;
        }
        token.label = pkcs11String(reinterpret_cast<const char*>(tokenInfo.label), sizeof(tokenInfo.label));
        token.manufacturer =
            pkcs11String(reinterpret_cast<const char*>(tokenInfo.manufacturerID), sizeof(tokenInfo.manufacturerID));
        token.model = pkcs11String(reinterpret_cast<const char*>(tokenInfo.model), sizeof(tokenInfo.model));
        token.serial = pkcs11String(reinterpret_cast<const char*>(tokenInfo.serialNumber), sizeof(tokenInfo.serialNumber));
        token.flags = tokenFlags(tokenInfo.flags);

        // Public read-only session: no login, so only public objects are visible.
        CK_SESSION_HANDLE session = 0;
        rv = f->C_OpenSession(slot, CKF_SERIAL_SESSION, nullptr, nullptr, &session);
        if (rv != CKR_OK) {
            token.note = tr("A session cannot be opened on this token (error 0x%1).").arg(static_cast<quint32>(rv), 0, 16);
            result.tokens << token;
            continue;
        }

        CK_OBJECT_CLASS objectClass = CKO_CERTIFICATE;
        CK_ATTRIBUTE search[] = {{CKA_CLASS, &objectClass, sizeof(objectClass)}};
        rv = f->C_FindObjectsInit(session, search, 1);
        if (rv == CKR_OK) {
            QList<CK_OBJECT_HANDLE> handles;
            CK_OBJECT_HANDLE batch[16];
            CK_ULONG found = 0;
            while (handles.size() < MaxCertificatesPerToken
                   && f->C_FindObjects(session, batch, 16, &found) == CKR_OK && found > 0) {
                for (CK_ULONG i = 0; i < found; ++i) {
                    handles << batch[i];
                }
            }
            f->C_FindObjectsFinal(session);

            for (const CK_OBJECT_HANDLE handle : handles) {
                QByteArray type;
                if (getAttribute(f, session, handle, CKA_CERTIFICATE_TYPE, &type, sizeof(CK_ULONG))
                    && type.size() == static_cast<int>(sizeof(CK_ULONG))) {
                    CK_ULONG certType = 0;
                    memcpy(&certType, type.constData(), sizeof(certType));
                    if (certType != CKC_X_509) {
                        continue; // WTLS and others are not shown
                    }
                }
                QByteArray value;
                if (!getAttribute(f, session, handle, CKA_VALUE, &value, MaxCertificateSize)) {
                    result.log << tr("%1: a certificate object cannot be read (private or unavailable).").arg(token.label);
                    continue;
                }
                Certificate certificate;
                QString error;
                if (!certificateFromDer(value, &certificate, &error)) {
                    result.log << tr("%1: a certificate object was ignored: %2").arg(token.label, error);
                    continue;
                }
                QByteArray label;
                if (getAttribute(f, session, handle, CKA_LABEL, &label, 1024)) {
                    certificate.label = QString::fromUtf8(label).trimmed();
                }
                QByteArray id;
                if (getAttribute(f, session, handle, CKA_ID, &id, 256)) {
                    certificate.keyId = QString::fromLatin1(id.toHex()).toUpper();
                }
                certificate.source = QStringLiteral("PKCS#11");
                certificate.info.format = QStringLiteral("PKCS#11");
                token.certificates << certificate;
            }
        } else {
            token.note = tr("The search for certificates failed (error 0x%1).").arg(static_cast<quint32>(rv), 0, 16);
        }
        f->C_CloseSession(session);

        if (token.certificates.isEmpty() && token.note.isEmpty()) {
            token.note = tr("No public certificate. Objects protected by the PIN are not shown: KEEGO never asks for "
                            "or sends a PIN.");
        }
        result.tokens << token;
    }

    f->C_Finalize(nullptr);
    return result;
}

#else // not Windows

HardwarePki::PivResult HardwarePki::scanPiv()
{
    PivResult result;
    result.error = tr("Not supported on this system.");
    return result;
}

HardwarePki::Pkcs11Result HardwarePki::scanPkcs11(const QString& modulePath)
{
    Pkcs11Result result;
    result.module.path = modulePath;
    result.error = tr("Not supported on this system.");
    return result;
}

QStringList HardwarePki::candidateModules()
{
    return {};
}

QString HardwarePki::signatureState(const QString&)
{
    return QStringLiteral("unknown");
}

#endif
