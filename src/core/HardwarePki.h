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

#ifndef KEEGO_HARDWAREPKI_H
#define KEEGO_HARDWAREPKI_H

#include "core/CertificateInfo.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

class Database;
class Entry;

/**
 * PKI on hardware keys: inventory of the X.509 certificates held by smart cards and security keys, and their
 * association with database entries. KEEGO extension (docs/keego-hardware-pki.md).
 *
 * Read-only and public data only:
 *  - PIV (PC/SC): the certificate objects of the PIV application are read with GET DATA. By the PIV standard a
 *    certificate is readable without PIN.
 *  - PKCS#11: a module chosen by the user (a DLL of the token maker, e.g. OpenSC) is loaded in this process;
 *    the certificates are listed through a public read-only session.
 * KEEGO never asks for, sends or stores a PIN, never logs in to a token, never reads or uses a private key,
 * never signs. Private (login protected) objects are therefore not listed. No network.
 */
namespace HardwarePki
{
    struct Certificate
    {
        QString source;     // "PIV 9A", "PKCS#11"
        QString slotName;   // human name of the PIV slot, empty for PKCS#11
        QString label;      // CKA_LABEL, empty for PIV
        QString keyId;      // hex: PIV slot id ("9A") or CKA_ID
        QByteArray der;
        CertificateInfo info; // info.format is "PIV" or "PKCS#11"
    };

    struct Token
    {
        QString kind;        // "PIV" or "PKCS#11"
        QString location;    // PC/SC reader name, or "slot N"
        QString label;
        QString manufacturer;
        QString model;
        QString serial;
        QStringList flags;   // readable state of the token (PIN initialised, locked, ...)
        QString modulePath;  // PKCS#11 only
        QList<Certificate> certificates;
        QString note;        // why there is nothing to show, or a limit of what was read
    };

    struct ModuleInfo
    {
        QString path;
        QString manufacturer;
        QString description;
        QString cryptokiVersion;
        QString libraryVersion;
        QString signature;   // see signatureText(): informative, not a trust decision
    };

    struct Pkcs11Result
    {
        ModuleInfo module;
        QList<Token> tokens;
        QString error;       // set when the module could not be used
        QStringList log;     // diagnostic lines (what was called, what it answered)
    };

    struct PivResult
    {
        QList<Token> tokens;
        QString error;       // e.g. the smart card service is not available
        QStringList log;
    };

    // ---------------------------------------------------------------- scans (hardware / DLL access)
    /** One entry per PC/SC reader with a card: PIV certificates (slots 9A, 9C, 9D, 9E and retired 82-95). */
    PivResult scanPiv();
    /** Loads the PKCS#11 module and lists the tokens and their public certificates. Never logs in. */
    Pkcs11Result scanPkcs11(const QString& modulePath);
    /** Well-known PKCS#11 modules that exist on this computer (only existing files). */
    QStringList candidateModules();
    /** "signed" / "unsigned" / "invalid" / "unknown": Authenticode state of a file, local check only, no network. */
    QString signatureState(const QString& path);
    QString signatureText(const QString& state);

    // ---------------------------------------------------------------- pure helpers (tested)
    /** PIV data object id of a slot ("9A" -> 0x5FC105); 0 if unknown. */
    quint32 pivObjectId(const QString& slot);
    /** All PIV certificate slots: "9A", "9C", "9D", "9E", then retired "82".."95". */
    QStringList pivSlots();
    QString pivSlotName(const QString& slot);
    /** The APDU "GET DATA" for a PIV object id. */
    QByteArray pivGetDataApdu(quint32 objectId);
    /** Extracts the DER certificate from a PIV certificate object (tag 53 containing 70, 71, FE). */
    bool parsePivCertificateObject(const QByteArray& object, QByteArray* der, QString* error);
    /** Text of a fixed-size, space padded PKCS#11 string. */
    QString pkcs11String(const char* data, int size);
    /** Parses DER into a Certificate (source/slot left to the caller); false with a message on error. */
    bool certificateFromDer(const QByteArray& der, Certificate* out, QString* error);

    // ---------------------------------------------------------------- association with entries
    /** Custom attribute marking an entry that is associated with a hardware certificate ("KEEGO.PKI" = "1"). */
    QString markerAttribute();
    QString attribute(const char* name);
    bool isAssociated(const Entry* entry);

    struct Association
    {
        Entry* entry = nullptr;
        QString kind;
        QString tokenLabel;
        QString tokenSerial;
        QString location;
        QString modulePath;
        QString keyId;
        CertificateInfo info;
    };

    /**
     * Associates a certificate of a token with an entry: public data only (attributes and the public .cer as
     * attachment). With `existing` null a new entry is created in the group "Hardware certificates", with its
     * expiry set to the certificate's. An existing entry keeps its own expiry. The PIN is never stored.
     * Returns the entry, or null with `error` (e.g. the entry is already associated with another certificate
     * and `replace` is false).
     */
    Entry* associate(Database* db,
                     Entry* existing,
                     const Token& token,
                     const Certificate& certificate,
                     bool replace,
                     QString* error);
    /** Associations found in a database (recycle bin excluded), soonest expiry first. */
    QList<Association> associations(const Database* db);
} // namespace HardwarePki

#endif // KEEGO_HARDWAREPKI_H
