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

#ifndef KEEGO_CERTIFICATEVAULT_H
#define KEEGO_CERTIFICATEVAULT_H

#include "core/CertificateInfo.h"

class Database;
class Entry;
class Group;

/**
 * Certificate vault: certificates (.p12/.pfx/.pem/.cer/.crt/.der/.p7b) stored as ordinary database entries.
 *
 * KEEGO extension, optional and documented (docs/keego-certificate-vault.md). Nothing new is added to the
 * file format: an entry is a vault item when it carries the custom attribute "KEEGO.Certificate" = "1".
 * The file itself is an entry attachment (encrypted with the database, like any attachment); for PKCS#12 the
 * file password is stored in the entry's password field. Public data (subject, issuer, SHA-256, dates) is
 * copied to custom attributes so that the list can be shown without opening the file, and the entry's
 * expiry date is set to the certificate's notAfter so that KeePassXC's own expiry features apply.
 * A KeePassXC without this fork still sees normal entries with an attachment.
 */
namespace CertificateVault
{
    struct Item
    {
        Entry* entry = nullptr;
        CertificateInfo info; // rebuilt from the entry attributes (info.commonName is the entry title, i.e. the name)
        QString description;  // the entry notes
    };

    /** Imports a file into `target` (default: a "Certificates" group at the root). Returns null on error. */
    Entry* importData(Database* db,
                      Group* target,
                      const QString& fileName,
                      const QByteArray& data,
                      const QString& password,
                      QString* error);
    Entry* importFile(Database* db, Group* target, const QString& path, const QString& password, QString* error);

    struct BundleResult
    {
        QList<Entry*> entries; // created entries
        int imported = 0;
        int duplicates = 0; // certificates already in the vault (skipped)
        QString error;      // set when nothing could be read or imported
    };
    /**
     * Imports every certificate of a file. A chain or bundle without private key (.p7b, PEM with several blocks)
     * gives one entry per certificate; a PKCS#12 file, a file with a private key or a single certificate is kept
     * whole as one entry. Certificates already in the vault are skipped and counted, not an error.
     */
    BundleResult importBundle(Database* db, Group* target, const QString& fileName, const QByteArray& data, const QString& password);

    bool isVaultEntry(const Entry* entry);

    /**
     * Removes a vault entry: moved to the recycle bin, or DELETED for good when the database has no recycle bin
     * (check deletesPermanently() first). Returns false, and does nothing, for an entry that is not a vault item.
     */
    bool remove(Database* db, Entry* entry);
    /** True when remove() deletes for good (recycle bin disabled). */
    bool deletesPermanently(const Database* db);

    enum class ExportFormat
    {
        Pem,      // the certificate alone (public data), PEM text
        Der,      // the certificate alone (public data), binary DER
        Original, // the stored file as imported: may contain the private key (PEM with key, PKCS#12)
    };
    /** Name of the stored file of a vault entry (empty if none). */
    QString storedFileName(const Entry* entry);
    /** True when the stored file holds a private key (exporting it as Original exports the key too). */
    bool storedFileHasPrivateKey(const Entry* entry);
    /**
     * Bytes to write for an export. Pem/Der read the stored file (the entry password opens a PKCS#12 file, Windows
     * only) and return the certificate whose SHA-256 is that of the entry: never any key material.
     * Returns an empty array on error, with a message in `error`.
     */
    QByteArray exportData(const Entry* entry, ExportFormat format, QString* error);
    /**
     * Name proposed for a vault entry when none was given: the CN of the certificate subject, else the stored file
     * name. Empty for an entry that is not a vault item.
     */
    QString defaultName(const Entry* entry);
    /**
     * Gives a vault entry its own name (the entry title) and a free description (the entry notes). Both are ordinary
     * entry fields, so nothing is added to the file format and a KeePassXC without this fork shows them too.
     * An empty name goes back to defaultName(). The previous version is kept in the entry history. Returns false,
     * and changes nothing, for an entry that is not a vault item or is in the recycle bin.
     */
    bool setNameAndDescription(Entry* entry, const QString& name, const QString& description);
    /** All vault items of a database (recycle bin excluded), soonest expiry first. */
    QList<Item> items(const Database* db);
    /** Items expired or expiring within `days` days. */
    QList<Item> expiring(const Database* db, int days, const QDateTime& now = QDateTime::currentDateTimeUtc());

    // custom attribute names
    QString markerAttribute();
    QString attribute(const char* name);
} // namespace CertificateVault

#endif // KEEGO_CERTIFICATEVAULT_H
