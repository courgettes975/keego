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

#include "Fido2Keyring.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>

#include <botan/cipher_mode.h>
#include <botan/mem_ops.h>
#include <botan/pwdhash.h>

#include "config-keepassx.h"
#include "crypto/Random.h"

namespace
{
    constexpr int NonceSize = 12;
    constexpr int TagSize = 16;
    constexpr int MinCredentialIdSize = 16;
    constexpr int MaxCredentialIdSize = 1024;
    constexpr int MaxLabelSize = 256;

    QString tr(const char* s)
    {
        return QCoreApplication::translate("Fido2Keyring", s);
    }

    // Best-effort scrubbing of secret material held in a QByteArray
    void wipe(QByteArray& bytes)
    {
        if (!bytes.isEmpty()) {
            Botan::secure_scrub_memory(bytes.data(), static_cast<size_t>(bytes.size()));
        }
        bytes.clear();
    }

    void setError(QString* error, const QString& message)
    {
        if (error) {
            *error = message;
        }
    }

    bool decodeBase64(const QJsonValue& value, QByteArray& out)
    {
        if (!value.isString()) {
            return false;
        }
        const auto result = QByteArray::fromBase64Encoding(value.toString().toLatin1(),
                                                           QByteArray::AbortOnBase64DecodingErrors);
        if (result.decodingStatus != QByteArray::Base64DecodingStatus::Ok) {
            return false;
        }
        out = result.decoded;
        return true;
    }

    QByteArray wrapKeyFor(const QByteArray& secret, const QByteArray& salt, const QByteArray& credentialId)
    {
        QByteArray info("KEEGO-FIDO2-v1 wrap");
        info.append('\0');
        info.append(credentialId);
        return Fido2Keyring::hkdfSha256(secret, salt, info);
    }

    Botan::Cipher_Dir direction(bool encrypt)
    {
#ifdef WITH_BOTAN3
        return encrypt ? Botan::Cipher_Dir::Encryption : Botan::Cipher_Dir::Decryption;
#else
        return encrypt ? Botan::Cipher_Dir::ENCRYPTION : Botan::Cipher_Dir::DECRYPTION;
#endif
    }

    // Key derived from the password hash for the "key alone" recovery wrap (see Fido2PasswordWrap)
    bool passwordWrapKey(const QByteArray& passwordKey, const Fido2PasswordWrap& p, QByteArray& out)
    {
        out.clear();
        if (passwordKey.size() != 32 || !p.isValid()) {
            return false;
        }
        try {
            QByteArray stretched(32, '\0');
            // from_params for Argon2: i1 == memory in KiB, i2 == iterations, i3 == parallelism
            auto hash = Botan::PasswordHashFamily::create_or_throw("Argon2id")
                            ->from_params(p.memoryKiB, p.iterations, p.parallelism);
            hash->derive_key(reinterpret_cast<uint8_t*>(stretched.data()),
                             stretched.size(),
                             passwordKey.constData(),
                             passwordKey.size(),
                             reinterpret_cast<const uint8_t*>(p.salt.constData()),
                             p.salt.size());
            out = Fido2Keyring::hkdfSha256(stretched, p.salt, QByteArray("KEEGO-FIDO2-v1 password wrap"));
            wipe(stretched);
            return true;
        } catch (const std::exception&) {
            out.clear();
            return false;
        }
    }
} // namespace

bool Fido2PasswordWrap::isValid() const
{
    return salt.size() == Fido2KeyData::SaltSize && wrapped.size() == Fido2KeyData::WrappedSize
           && memoryKiB >= MinMemoryKiB && memoryKiB <= MaxMemoryKiB && iterations >= 1
           && iterations <= MaxIterations && parallelism >= 1 && parallelism <= MaxParallelism;
}

// ---------------------------------------------------------------------------------------------
// Fido2KeyData
// ---------------------------------------------------------------------------------------------

QString Fido2KeyData::publicDataKey()
{
    return QStringLiteral("KEEGO_FIDO2");
}

QString Fido2KeyData::defaultRpId()
{
    return QStringLiteral("keego.local");
}

bool Fido2KeyData::isEnrolled() const
{
    return !credentials.isEmpty();
}

bool Fido2KeyData::removeCredential(int index)
{
    if (index < 0 || index >= credentials.size()) {
        return false;
    }
    credentials.removeAt(index);
    return true;
}

QByteArray Fido2KeyData::toJson() const
{
    QJsonArray list;
    for (const auto& c : credentials) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), QString::fromLatin1(c.id.toBase64()));
        o.insert(QStringLiteral("label"), c.label);
        o.insert(QStringLiteral("salt"), QString::fromLatin1(c.salt.toBase64()));
        o.insert(QStringLiteral("wrapped"), QString::fromLatin1(c.wrapped.toBase64()));
        list.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), version);
    root.insert(QStringLiteral("rpId"), rpId);
    root.insert(QStringLiteral("credentials"), list);
    if (keyOnly) {
        root.insert(QStringLiteral("keyOnly"), true); // composite key = the FIDO2 component alone
    }
    if (keyOnly && passwordWrap.isValid()) {
        QJsonObject pw;
        pw.insert(QStringLiteral("salt"), QString::fromLatin1(passwordWrap.salt.toBase64()));
        pw.insert(QStringLiteral("memoryKiB"), static_cast<double>(passwordWrap.memoryKiB));
        pw.insert(QStringLiteral("iterations"), static_cast<double>(passwordWrap.iterations));
        pw.insert(QStringLiteral("parallelism"), static_cast<double>(passwordWrap.parallelism));
        pw.insert(QStringLiteral("wrapped"), QString::fromLatin1(passwordWrap.wrapped.toBase64()));
        root.insert(QStringLiteral("passwordWrap"), pw);
    }
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool Fido2KeyData::fromJson(const QByteArray& json, Fido2KeyData& out, QString* error)
{
    out = Fido2KeyData();

    if (json.size() > MaxJsonSize) {
        setError(error, tr("The FIDO2 key information of this database is too large."));
        return false;
    }

    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        setError(error, tr("The FIDO2 key information of this database is not valid."));
        return false;
    }
    const auto root = doc.object();

    const auto versionValue = root.value(QStringLiteral("version"));
    if (!versionValue.isDouble()) {
        setError(error, tr("The FIDO2 key information of this database has no version."));
        return false;
    }
    const int version = versionValue.toInt(-1);
    if (version < 1) {
        setError(error, tr("The FIDO2 key information of this database has an invalid version."));
        return false;
    }
    if (version > FormatVersion) {
        setError(error, tr("This database uses a newer FIDO2 key format (version %1). Update KEEGO.").arg(version));
        return false;
    }

    Fido2KeyData parsed;
    parsed.version = version;
    parsed.rpId = root.value(QStringLiteral("rpId")).toString();
    if (parsed.rpId.isEmpty()) {
        setError(error, tr("The FIDO2 key information of this database has no relying party."));
        return false;
    }

    const auto list = root.value(QStringLiteral("credentials"));
    if (!list.isArray() || list.toArray().isEmpty()) {
        setError(error, tr("The database does not list any FIDO2 key."));
        return false;
    }
    if (list.toArray().size() > MaxCredentials) {
        setError(error, tr("The database lists too many FIDO2 keys."));
        return false;
    }

    for (const auto& item : list.toArray()) {
        if (!item.isObject()) {
            setError(error, tr("A FIDO2 key entry of this database is not valid."));
            return false;
        }
        const auto o = item.toObject();
        Fido2Credential c;
        if (!decodeBase64(o.value(QStringLiteral("id")), c.id) || c.id.size() < MinCredentialIdSize
            || c.id.size() > MaxCredentialIdSize || !decodeBase64(o.value(QStringLiteral("salt")), c.salt)
            || c.salt.size() != SaltSize || !decodeBase64(o.value(QStringLiteral("wrapped")), c.wrapped)
            || c.wrapped.size() != WrappedSize) {
            setError(error, tr("A FIDO2 key entry of this database is damaged."));
            return false;
        }
        c.label = o.value(QStringLiteral("label")).toString().left(MaxLabelSize);
        parsed.credentials.append(c);
    }

    // "key alone" without recovery password: the flag alone (a recovery wrap implies it as well)
    parsed.keyOnly = root.value(QStringLiteral("keyOnly")).toBool(false);

    // optional "key alone" recovery wrap: when present it must be fully valid (never half trusted)
    const auto pwValue = root.value(QStringLiteral("passwordWrap"));
    if (!pwValue.isUndefined()) {
        const auto pw = pwValue.toObject();
        Fido2PasswordWrap wrap;
        const auto memory = pw.value(QStringLiteral("memoryKiB"));
        const auto iterations = pw.value(QStringLiteral("iterations"));
        const auto parallelism = pw.value(QStringLiteral("parallelism"));
        if (!pwValue.isObject() || !decodeBase64(pw.value(QStringLiteral("salt")), wrap.salt)
            || !decodeBase64(pw.value(QStringLiteral("wrapped")), wrap.wrapped) || !memory.isDouble()
            || !iterations.isDouble() || !parallelism.isDouble() || memory.toDouble() < 0
            || memory.toDouble() > 4294967295.0 || iterations.toDouble() < 0 || iterations.toDouble() > 4294967295.0
            || parallelism.toDouble() < 0 || parallelism.toDouble() > 4294967295.0) {
            setError(error, tr("The recovery password information of this database is damaged."));
            return false;
        }
        wrap.memoryKiB = static_cast<quint32>(memory.toDouble());
        wrap.iterations = static_cast<quint32>(iterations.toDouble());
        wrap.parallelism = static_cast<quint32>(parallelism.toDouble());
        if (!wrap.isValid()) {
            setError(error, tr("The recovery password information of this database is not valid."));
            return false;
        }
        parsed.passwordWrap = wrap;
        parsed.keyOnly = true;
    }

    out = parsed;
    return true;
}

bool Fido2KeyData::isPresent(const QVariantMap& publicCustomData)
{
    return publicCustomData.contains(publicDataKey());
}

bool Fido2KeyData::read(const QVariantMap& publicCustomData, Fido2KeyData& out, QString* error)
{
    out = Fido2KeyData();
    const auto it = publicCustomData.constFind(publicDataKey());
    if (it == publicCustomData.constEnd()) {
        setError(error, tr("This database does not use a FIDO2 key."));
        return false;
    }
    const auto json = it->typeId() == QMetaType::QString ? it->toString().toUtf8() : it->toByteArray();
    return fromJson(json, out, error);
}

void Fido2KeyData::write(QVariantMap& publicCustomData) const
{
    if (!isEnrolled()) {
        remove(publicCustomData);
        return;
    }
    publicCustomData.insert(publicDataKey(), QString::fromUtf8(toJson()));
}

void Fido2KeyData::remove(QVariantMap& publicCustomData)
{
    publicCustomData.remove(publicDataKey());
}

// ---------------------------------------------------------------------------------------------
// Fido2Keyring
// ---------------------------------------------------------------------------------------------

QByteArray Fido2Keyring::hkdfSha256(const QByteArray& ikm, const QByteArray& salt, const QByteArray& info)
{
    const auto effectiveSalt = salt.isEmpty() ? QByteArray(32, '\0') : salt;
    auto prk = QMessageAuthenticationCode::hash(ikm, effectiveSalt, QCryptographicHash::Sha256);
    auto okm = QMessageAuthenticationCode::hash(info + QByteArray(1, 1), prk, QCryptographicHash::Sha256);
    wipe(prk);
    return okm;
}

QByteArray Fido2Keyring::wrap(const QByteArray& secret,
                              const QByteArray& salt,
                              const QByteArray& credentialId,
                              const QByteArray& component,
                              QString* error)
{
    if (secret.size() != 32 || component.size() != ComponentSize || salt.size() != Fido2KeyData::SaltSize) {
        setError(error, tr("Invalid FIDO2 key material."));
        return {};
    }
    try {
        auto key = wrapKeyFor(secret, salt, credentialId);
        struct Scrub
        {
            QByteArray& b;
            ~Scrub()
            {
                wipe(b);
            }
        } scrub{key};
        const auto nonce = randomGen()->randomArray(NonceSize);

        auto cipher = Botan::Cipher_Mode::create_or_throw("AES-256/GCM", direction(true));
        cipher->set_key(reinterpret_cast<const uint8_t*>(key.constData()), key.size());
        cipher->start(reinterpret_cast<const uint8_t*>(nonce.constData()), nonce.size());

        Botan::secure_vector<uint8_t> buffer(component.begin(), component.end());
        cipher->finish(buffer);
        return nonce + QByteArray(reinterpret_cast<const char*>(buffer.data()), static_cast<int>(buffer.size()));
    } catch (const std::exception& e) {
        setError(error, QString::fromUtf8(e.what()));
        return {};
    }
}

bool Fido2Keyring::unwrap(const QByteArray& secret,
                          const QByteArray& salt,
                          const QByteArray& credentialId,
                          const QByteArray& wrapped,
                          QByteArray& component)
{
    component.clear();
    if (secret.size() != 32 || salt.size() != Fido2KeyData::SaltSize
        || wrapped.size() != NonceSize + ComponentSize + TagSize) {
        return false;
    }
    try {
        auto key = wrapKeyFor(secret, salt, credentialId);
        struct Scrub
        {
            QByteArray& b;
            ~Scrub()
            {
                wipe(b);
            }
        } scrub{key};
        const auto nonce = wrapped.left(NonceSize);
        const auto body = wrapped.mid(NonceSize);

        auto cipher = Botan::Cipher_Mode::create_or_throw("AES-256/GCM", direction(false));
        cipher->set_key(reinterpret_cast<const uint8_t*>(key.constData()), key.size());
        cipher->start(reinterpret_cast<const uint8_t*>(nonce.constData()), nonce.size());

        Botan::secure_vector<uint8_t> buffer(body.begin(), body.end());
        cipher->finish(buffer); // throws when the authentication tag does not match
        if (buffer.size() != ComponentSize) {
            return false;
        }
        component = QByteArray(reinterpret_cast<const char*>(buffer.data()), static_cast<int>(buffer.size()));
        return true;
    } catch (const std::exception&) {
        component.clear();
        return false;
    }
}

bool Fido2Keyring::wrapForPassword(const QByteArray& passwordKey,
                                   const QByteArray& component,
                                   Fido2PasswordWrap& out,
                                   QString* error,
                                   quint32 memoryKiB,
                                   quint32 iterations,
                                   quint32 parallelism)
{
    Fido2PasswordWrap p;
    p.salt = randomGen()->randomArray(Fido2KeyData::SaltSize);
    p.wrapped = QByteArray(Fido2KeyData::WrappedSize, '\0'); // placeholder so isValid() checks the parameters
    p.memoryKiB = memoryKiB;
    p.iterations = iterations;
    p.parallelism = parallelism;
    if (component.size() != ComponentSize || !p.isValid()) {
        setError(error, tr("Invalid FIDO2 key material."));
        return false;
    }

    QByteArray key;
    if (!passwordWrapKey(passwordKey, p, key)) {
        setError(error, tr("The recovery password could not be processed."));
        return false;
    }
    struct Scrub
    {
        QByteArray& b;
        ~Scrub()
        {
            wipe(b);
        }
    } scrub{key};

    try {
        const auto nonce = randomGen()->randomArray(NonceSize);
        auto cipher = Botan::Cipher_Mode::create_or_throw("AES-256/GCM", direction(true));
        cipher->set_key(reinterpret_cast<const uint8_t*>(key.constData()), key.size());
        cipher->start(reinterpret_cast<const uint8_t*>(nonce.constData()), nonce.size());
        Botan::secure_vector<uint8_t> buffer(component.begin(), component.end());
        cipher->finish(buffer);
        p.wrapped = nonce + QByteArray(reinterpret_cast<const char*>(buffer.data()), static_cast<int>(buffer.size()));
    } catch (const std::exception& e) {
        setError(error, QString::fromUtf8(e.what()));
        return false;
    }
    if (!p.isValid()) {
        setError(error, tr("Invalid FIDO2 key material."));
        return false;
    }
    out = p;
    return true;
}

bool Fido2Keyring::unlockWithPassword(const QByteArray& passwordKey, const Fido2PasswordWrap& wrap, QByteArray& component)
{
    component.clear();
    QByteArray key;
    if (!passwordWrapKey(passwordKey, wrap, key)) {
        return false;
    }
    struct Scrub
    {
        QByteArray& b;
        ~Scrub()
        {
            wipe(b);
        }
    } scrub{key};

    try {
        const auto nonce = wrap.wrapped.left(NonceSize);
        const auto body = wrap.wrapped.mid(NonceSize);
        auto cipher = Botan::Cipher_Mode::create_or_throw("AES-256/GCM", direction(false));
        cipher->set_key(reinterpret_cast<const uint8_t*>(key.constData()), key.size());
        cipher->start(reinterpret_cast<const uint8_t*>(nonce.constData()), nonce.size());
        Botan::secure_vector<uint8_t> buffer(body.begin(), body.end());
        cipher->finish(buffer); // throws when the password is wrong (authentication tag mismatch)
        if (buffer.size() != ComponentSize) {
            return false;
        }
        component = QByteArray(reinterpret_cast<const char*>(buffer.data()), static_cast<int>(buffer.size()));
        return true;
    } catch (const std::exception&) {
        component.clear();
        return false;
    }
}

namespace
{
    bool createRecord(Fido2Backend& backend,
                      const QString& rpId,
                      const QString& label,
                      const QByteArray& component,
                      Fido2Credential& record,
                      QString* error)
    {
        QByteArray credentialId;
        if (!backend.makeCredential(rpId, label, credentialId, error)) {
            return false;
        }
        if (credentialId.size() < 16 || credentialId.size() > 1024) {
            setError(error, tr("The FIDO2 key returned an unusable credential."));
            return false;
        }

        const auto salt = randomGen()->randomArray(Fido2KeyData::SaltSize);
        QByteArray secret;
        if (!backend.hmacSecret(rpId, credentialId, salt, secret, error)) {
            return false;
        }
        if (secret.size() != 32) {
            setError(error, tr("The FIDO2 key does not support the hmac-secret extension."));
            return false;
        }

        QString wrapError;
        const auto wrapped = Fido2Keyring::wrap(secret, salt, credentialId, component, &wrapError);
        wipe(secret);
        if (wrapped.isEmpty()) {
            setError(error, wrapError);
            return false;
        }

        record.id = credentialId;
        record.label = label.left(256);
        record.salt = salt;
        record.wrapped = wrapped;
        return true;
    }
} // namespace

bool Fido2Keyring::enrollFirst(
    Fido2Backend& backend, const QString& label, Fido2KeyData& data, QByteArray& component, QString* error)
{
    component.clear();
    const auto fresh = randomGen()->randomArray(ComponentSize);
    Fido2KeyData candidate;
    Fido2Credential record;
    if (!createRecord(backend, candidate.rpId, label, fresh, record, error)) {
        return false;
    }
    candidate.credentials.append(record);
    data = candidate;
    component = fresh;
    return true;
}

bool Fido2Keyring::enrollAdditional(Fido2Backend& backend,
                                    const QString& label,
                                    const QByteArray& component,
                                    Fido2KeyData& data,
                                    QString* error)
{
    if (component.size() != ComponentSize) {
        setError(error, tr("Invalid FIDO2 key material."));
        return false;
    }
    if (!data.isEnrolled()) {
        setError(error, tr("This database does not use a FIDO2 key yet."));
        return false;
    }
    if (data.credentials.size() >= Fido2KeyData::MaxCredentials) {
        setError(error, tr("This database already has the maximum number of FIDO2 keys."));
        return false;
    }
    Fido2Credential record;
    if (!createRecord(backend, data.rpId, label, component, record, error)) {
        return false;
    }
    data.credentials.append(record);
    return true;
}

bool Fido2Keyring::unlock(Fido2Backend& backend, const Fido2KeyData& data, QByteArray& component, QString* error)
{
    component.clear();
    if (!data.isEnrolled()) {
        setError(error, tr("This database does not use a FIDO2 key."));
        return false;
    }

    QString lastError;
    for (const auto& credential : data.credentials) {
        QByteArray secret;
        QString backendError;
        if (!backend.hmacSecret(data.rpId, credential.id, credential.salt, secret, &backendError)) {
            lastError = backendError;
            continue;
        }
        const bool ok = secret.size() == 32 && unwrap(secret, credential.salt, credential.id, credential.wrapped, component);
        wipe(secret);
        if (ok) {
            return true;
        }
        lastError = tr("This FIDO2 key does not match the database.");
    }

    setError(error, lastError.isEmpty() ? tr("No FIDO2 key matched this database.") : lastError);
    return false;
}

// ---------------------------------------------------------------------------------------------
// Fido2ComponentKey
// ---------------------------------------------------------------------------------------------

QUuid Fido2ComponentKey::UUID("d6b2f3a4-6a27-4c4d-9f4e-4b1b1e5c7a10");

Fido2ComponentKey::Fido2ComponentKey(const QByteArray& component)
    : Key(UUID)
{
    setRawKey(component);
}

QByteArray Fido2ComponentKey::rawKey() const
{
    return {m_key.data(), static_cast<int>(m_key.size())};
}

void Fido2ComponentKey::setRawKey(const QByteArray& data)
{
    m_key.assign(data.begin(), data.end());
}

QByteArray Fido2ComponentKey::serialize() const
{
    return rawKey();
}

void Fido2ComponentKey::deserialize(const QByteArray& data)
{
    setRawKey(data);
}
