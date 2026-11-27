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

#ifndef KEEGO_SSHKEYMANAGER_H
#define KEEGO_SSHKEYMANAGER_H

#include <QByteArray>
#include <QList>
#include <QString>

class Database;
class Entry;
class Group;

/**
 * SSH key manager: inventory, creation and import of SSH keys stored in a database.
 *
 * Built on the existing KeePassXC SSH support (OpenSSHKey, KeeAgentSettings): a key is the attachment of an
 * ordinary entry, optionally configured for the SSH agent through the "KeeAgent.settings" attachment.
 * Keys created here are configured so that the existing agent features (add at unlock, remove at lock,
 * confirmation, lifetime) work as for any other key. Nothing is added to the file format.
 *
 * Limits: generated private keys are NOT passphrase-encrypted (they are protected by the database, like every
 * attachment); an encrypted key is listed but its fingerprint is only available if the key format exposes
 * the public part without the passphrase.
 */
namespace SshKeyManager
{
    enum class KeyType
    {
        Ed25519,
        Rsa,
        Ecdsa
    };

    struct KeyInfo
    {
        Entry* entry = nullptr;
        QString type;              // "ssh-ed25519", "ssh-rsa", "ecdsa-sha2-nistp256"...
        QString sha256;            // "SHA256:..." (as shown by ssh-keygen -l)
        QString md5;               // "MD5:..." (legacy display)
        QString comment;
        QString publicKey;         // one line, ready for authorized_keys
        QString attachmentName;    // attachment holding the private key
        bool encrypted = false;    // private key protected by a passphrase
        bool agentConfigured = false; // the entry has KeeAgent settings selecting this key
        bool infoAvailable = false; // type and fingerprint could be read
    };

    /** Keys found in a database (recycle bin excluded), in database order. */
    QList<KeyInfo> list(const Database* db);

    /** Valid key sizes for a type (empty for Ed25519 which has a fixed size). */
    QList<int> bitSizes(KeyType type);
    int defaultBits(KeyType type);

    /**
     * Generates a key and stores it as an entry (private key and ".pub" attachments, KeeAgent settings,
     * public key in the notes, tag "ssh"). expiryDays <= 0 means no expiry date.
     */
    Entry* generate(Database* db,
                    Group* target,
                    KeyType type,
                    int bits,
                    const QString& comment,
                    int expiryDays,
                    QString* error);

    /** Imports a private key file (OpenSSH or PEM format). Refuses a key already in the database. */
    Entry* importKey(Database* db,
                     Group* target,
                     const QString& fileName,
                     const QByteArray& data,
                     const QString& comment,
                     int expiryDays,
                     QString* error);

    /** Public key line followed by a newline, as written to a .pub file. */
    QByteArray publicKeyFile(const KeyInfo& key);

    constexpr int MaxKeyFileSize = 1024 * 1024;
} // namespace SshKeyManager

#endif // KEEGO_SSHKEYMANAGER_H
