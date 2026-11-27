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
 * Certificate vault: certificates (.p12/.pfx/.pem/.cer/.crt/.der) stored as ordinary database entries.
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
        CertificateInfo info; // rebuilt from the entry attributes
    };

    /** Imports a file into `target` (default: a "Certificates" group at the root). Returns null on error. */
    Entry* importData(Database* db,
                      Group* target,
                      const QString& fileName,
                      const QByteArray& data,
                      const QString& password,
                      QString* error);
    Entry* importFile(Database* db, Group* target, const QString& path, const QString& password, QString* error);

    bool isVaultEntry(const Entry* entry);
    /** All vault items of a database (recycle bin excluded), soonest expiry first. */
    QList<Item> items(const Database* db);
    /** Items expired or expiring within `days` days. */
    QList<Item> expiring(const Database* db, int days, const QDateTime& now = QDateTime::currentDateTimeUtc());

    // custom attribute names
    QString markerAttribute();
    QString attribute(const char* name);
} // namespace CertificateVault

#endif // KEEGO_CERTIFICATEVAULT_H
