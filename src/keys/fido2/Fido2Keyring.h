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

#ifndef KEEGO_FIDO2KEYRING_H
#define KEEGO_FIDO2KEYRING_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUuid>
#include <QVariantMap>

#include <botan/secmem.h>

#include "keys/Key.h"
#include "keys/fido2/Fido2Backend.h"

/**
 * KEEGO FIDO2 key extension (optional, KDBX4 only).
 *
 * Design: the database gets one random 32-byte "FIDO2 key component" K that is added to the
 * composite key next to the password (K is never stored in clear). For every enrolled
 * authenticator i, K is wrapped (AES-256-GCM) with a key derived from that authenticator's
 * hmac-secret:
 *
 *   secret_i  = hmac-secret(credentialId_i, salt_i)              (computed inside the key)
 *   wrapKey_i = HKDF-SHA256(secret_i, salt_i, "KEEGO-FIDO2-v1 wrap" || 0x00 || credentialId_i)
 *   wrapped_i = nonce(12) || AES-256-GCM(wrapKey_i, nonce, K) || tag(16)
 *
 * Any enrolled authenticator can therefore unwrap the same K (primary + backup keys). The records
 * (credential id, salt, wrapped blob, label) are not secret and are stored as versioned JSON in the
 * KDBX4 public custom data under "KEEGO_FIDO2", which other clients ignore without corruption.
 * A database that uses it cannot be opened by standard KeePassXC.
 */
struct Fido2Credential
{
    QByteArray id; // credential id returned by the authenticator
    QString label; // user-visible name ("Feitian bureau")
    QByteArray salt; // 32 bytes, random per credential
    QByteArray wrapped; // 60 bytes: nonce || ciphertext || tag
};

/**
 * "Key alone" mode (optional field "passwordWrap" of the record, KEEGO extension).
 *
 * The composite key of the database is then the FIDO2 component K only (no password component). So that the
 * database password stays usable as a recovery way, K is also wrapped under the password:
 *
 *   pw       = SHA-256(password)                                  (what PasswordKey::rawKey() returns)
 *   stretched = Argon2id(pw, salt, memoryKiB, iterations, parallelism)  (32 bytes)
 *   wrapKey  = HKDF-SHA256(stretched, salt, "KEEGO-FIDO2-v1 password wrap")
 *   wrapped  = nonce(12) || AES-256-GCM(wrapKey, nonce, K) || tag(16)
 *
 * The record is public (read before unlocking), so the Argon2 parameters are bounded when read.
 */
struct Fido2PasswordWrap
{
    static constexpr quint32 MinMemoryKiB = 8 * 1024;
    static constexpr quint32 MaxMemoryKiB = 1024 * 1024; // 1 GiB: a hostile file cannot exhaust memory
    static constexpr quint32 MaxIterations = 100;
    static constexpr quint32 MaxParallelism = 16;
    static constexpr quint32 DefaultMemoryKiB = 128 * 1024;
    static constexpr quint32 DefaultIterations = 4;
    static constexpr quint32 DefaultParallelism = 2;

    QByteArray salt; // 32 bytes, random
    quint32 memoryKiB = DefaultMemoryKiB;
    quint32 iterations = DefaultIterations;
    quint32 parallelism = DefaultParallelism;
    QByteArray wrapped; // 60 bytes: nonce || ciphertext || tag

    bool isValid() const;
};

struct Fido2KeyData
{
    static constexpr int FormatVersion = 1;
    static constexpr int SaltSize = 32;
    static constexpr int WrappedSize = 60;
    // Limits against hostile files: the record is read BEFORE unlocking, from an untrusted header
    static constexpr int MaxCredentials = 16;
    static constexpr int MaxJsonSize = 64 * 1024;
    static QString publicDataKey();
    static QString defaultRpId();

    int version = FormatVersion;
    QString rpId = defaultRpId();
    QList<Fido2Credential> credentials;
    bool keyOnly = false; // true when passwordWrap is present: the database opens with the key alone
    Fido2PasswordWrap passwordWrap;

    bool isEnrolled() const;
    bool removeCredential(int index);

    QByteArray toJson() const;
    static bool fromJson(const QByteArray& json, Fido2KeyData& out, QString* error);

    // KDBX4 public custom data helpers (the map is Database::publicCustomData())
    static bool isPresent(const QVariantMap& publicCustomData);
    static bool read(const QVariantMap& publicCustomData, Fido2KeyData& out, QString* error);
    void write(QVariantMap& publicCustomData) const; // removes the entry when nothing is enrolled
    static void remove(QVariantMap& publicCustomData);
};

namespace Fido2Keyring
{
    constexpr int ComponentSize = 32;

    // RFC 5869 HKDF-SHA256, single block (32 bytes of output)
    QByteArray hkdfSha256(const QByteArray& ikm, const QByteArray& salt, const QByteArray& info);

    QByteArray
    wrap(const QByteArray& secret, const QByteArray& salt, const QByteArray& credentialId, const QByteArray& component, QString* error);
    bool unwrap(const QByteArray& secret,
                const QByteArray& salt,
                const QByteArray& credentialId,
                const QByteArray& wrapped,
                QByteArray& component);

    // Key alone mode: wrap / unwrap the component under the database password (see Fido2PasswordWrap).
    // `passwordKey` is PasswordKey::rawKey() (32 bytes). Parameters are bounded (see Fido2PasswordWrap).
    bool wrapForPassword(const QByteArray& passwordKey,
                         const QByteArray& component,
                         Fido2PasswordWrap& out,
                         QString* error,
                         quint32 memoryKiB = Fido2PasswordWrap::DefaultMemoryKiB,
                         quint32 iterations = Fido2PasswordWrap::DefaultIterations,
                         quint32 parallelism = Fido2PasswordWrap::DefaultParallelism);
    bool unlockWithPassword(const QByteArray& passwordKey, const Fido2PasswordWrap& wrap, QByteArray& component);

    // Enrol the first authenticator of a database: creates a fresh random component.
    bool enrollFirst(Fido2Backend& backend, const QString& label, Fido2KeyData& data, QByteArray& component, QString* error);
    // Enrol another (backup) authenticator for an already unlocked database that knows the component.
    bool enrollAdditional(Fido2Backend& backend,
                          const QString& label,
                          const QByteArray& component,
                          Fido2KeyData& data,
                          QString* error);
    // Recover the component with any enrolled authenticator (tried in order).
    bool unlock(Fido2Backend& backend, const Fido2KeyData& data, QByteArray& component, QString* error);
} // namespace Fido2Keyring

/**
 * Static composite-key component carrying the unwrapped FIDO2 component K.
 */
class Fido2ComponentKey : public Key
{
public:
    explicit Fido2ComponentKey(const QByteArray& component = {});
    ~Fido2ComponentKey() override = default;

    QByteArray rawKey() const override;
    void setRawKey(const QByteArray& data) override;
    QByteArray serialize() const override;
    void deserialize(const QByteArray& data) override;

    static QUuid UUID;

private:
    Q_DISABLE_COPY(Fido2ComponentKey);
    Botan::secure_vector<char> m_key;
};

#endif // KEEGO_FIDO2KEYRING_H
