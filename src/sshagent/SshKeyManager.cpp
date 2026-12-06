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

#include "SshKeyManager.h"

#include "KeeAgentSettings.h"
#include "OpenSSHKey.h"
#include "OpenSSHKeyGen.h"
#include "core/Clock.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/Group.h"

#include <QCoreApplication>
#include <QFileInfo>

namespace
{
    QString tr(const char* text)
    {
        return QCoreApplication::translate("SshKeyManager", text);
    }

    QString attachmentPrefix(const QString& keyType)
    {
        if (keyType.startsWith(QLatin1String("ecdsa"))) {
            return QStringLiteral("id_ecdsa");
        }
        QString prefix = keyType;
        prefix.replace(QLatin1String("ssh-"), QLatin1String("id_"));
        return prefix.isEmpty() ? QStringLiteral("id_key") : prefix;
    }

    QString freeAttachmentName(const Entry* entry, const QString& prefix)
    {
        for (int i = 0; i < 100; ++i) {
            const QString name = i == 0 ? prefix : prefix + QLatin1Char('.') + QString::number(i);
            if (!entry->attachments()->hasKey(name)) {
                return name;
            }
        }
        return prefix + QStringLiteral(".new");
    }

    // Does this attachment look like a private key file?
    bool looksLikePrivateKey(const QByteArray& data)
    {
        return data.size() < SshKeyManager::MaxKeyFileSize && data.contains("-----BEGIN")
               && data.contains("PRIVATE KEY-----");
    }

    void fillInfo(SshKeyManager::KeyInfo& info, OpenSSHKey& key)
    {
        info.encrypted = key.encrypted();
        info.comment = key.comment();
        info.publicKey = key.publicKey();
        // fingerprint() answers "(encrypted)" when the public part cannot be read: only trust it with a public key
        info.infoAvailable = !info.publicKey.isEmpty();
        if (info.infoAvailable) {
            info.type = key.type();
            info.sha256 = key.fingerprint(QCryptographicHash::Sha256);
            info.md5 = key.fingerprint(QCryptographicHash::Md5);
        }
    }

    Group* sshGroup(Database* db)
    {
        const QString name = tr("SSH keys");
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

    Entry* storeKey(Database* db,
                    Group* target,
                    OpenSSHKey& key,
                    const QByteArray& privateData,
                    const QString& comment,
                    int expiryDays,
                    const QString& preferredName = QString())
    {
        auto* entry = new Entry();
        entry->setUuid(QUuid::createUuid()); // a new entry needs its own identity (lookups by UUID, KDBX)
        entry->setGroup(target ? target : sshGroup(db));

        // keep the name of an imported file (a legacy encrypted key has no readable type to name it after)
        const QString base = QFileInfo(preferredName).fileName();
        const QString name = freeAttachmentName(entry, base.isEmpty() ? attachmentPrefix(key.type()) : base);
        entry->attachments()->set(name, privateData);
        const QString publicLine = key.publicKey();
        if (!publicLine.isEmpty()) {
            entry->attachments()->set(name + QStringLiteral(".pub"), (publicLine + QLatin1Char('\n')).toUtf8());
            entry->setNotes(publicLine);
        }

        entry->setTitle(comment.isEmpty() ? tr("SSH key") : comment);
        entry->setTags(QStringLiteral("ssh"));

        KeeAgentSettings settings;
        settings.setSelectedType(QStringLiteral("attachment"));
        settings.setAttachmentName(name);
        settings.toEntry(entry);

        if (expiryDays > 0) {
            entry->setExpires(true);
            entry->setExpiryTime(Clock::currentDateTimeUtc().addDays(expiryDays));
        }
        return entry;
    }
} // namespace

QList<SshKeyManager::KeyInfo> SshKeyManager::list(const Database* db)
{
    QList<KeyInfo> result;
    if (!db || !db->rootGroup()) {
        return result;
    }

    for (Entry* entry : db->rootGroup()->entriesRecursive(false)) {
        if (entry->isRecycled()) {
            continue;
        }

        KeyInfo info;
        info.entry = entry;

        KeeAgentSettings settings;
        if (settings.fromEntry(entry) && settings.keyConfigured() && settings.selectedType() == "attachment") {
            // key selected for the agent
            info.agentConfigured = true;
            info.attachmentName = settings.attachmentName();
            OpenSSHKey key;
            if (settings.toOpenSSHKey(entry, key, false)) {
                fillInfo(info, key);
            } else if (entry->attachments()->hasKey(info.attachmentName)) {
                OpenSSHKey raw;
                if (raw.parsePKCS1PEM(entry->attachments()->value(info.attachmentName))) {
                    fillInfo(info, raw);
                }
            }
            if (entry->attachments()->hasKey(info.attachmentName)) {
                result << info;
            }
            continue;
        }

        // private key file attached to an entry without agent settings
        for (const QString& name : entry->attachments()->keys()) {
            if (name == QLatin1String("KeeAgent.settings")) {
                continue;
            }
            const QByteArray data = entry->attachments()->value(name);
            if (!looksLikePrivateKey(data)) {
                continue;
            }
            OpenSSHKey key;
            if (!key.parsePKCS1PEM(data)) {
                continue;
            }
            KeyInfo attached;
            attached.entry = entry;
            attached.attachmentName = name;
            fillInfo(attached, key);
            result << attached;
        }
    }
    return result;
}

QList<int> SshKeyManager::bitSizes(KeyType type)
{
    switch (type) {
    case KeyType::Rsa:
        return {2048, 3072, 4096};
    case KeyType::Ecdsa:
        return {256, 384, 521};
    default:
        return {};
    }
}

int SshKeyManager::defaultBits(KeyType type)
{
    switch (type) {
    case KeyType::Rsa:
        return 3072;
    case KeyType::Ecdsa:
        return 256;
    default:
        return 256;
    }
}

Entry* SshKeyManager::generate(Database* db,
                               Group* target,
                               KeyType type,
                               int bits,
                               const QString& comment,
                               int expiryDays,
                               QString* error)
{
    if (!db || !db->rootGroup()) {
        if (error) {
            *error = tr("No database.");
        }
        return nullptr;
    }
    if (type != KeyType::Ed25519 && !bitSizes(type).contains(bits)) {
        if (error) {
            *error = tr("Unsupported key size.");
        }
        return nullptr;
    }

    OpenSSHKey key;
    bool ok = false;
    switch (type) {
    case KeyType::Ed25519:
        ok = OpenSSHKeyGen::generateEd25519(key);
        break;
    case KeyType::Rsa:
        ok = OpenSSHKeyGen::generateRSA(key, bits);
        break;
    case KeyType::Ecdsa:
        ok = OpenSSHKeyGen::generateECDSA(key, bits);
        break;
    }
    if (!ok) {
        if (error) {
            *error = tr("Key generation failed.");
        }
        return nullptr;
    }
    key.setComment(comment);
    return storeKey(db, target, key, key.privateKey().toUtf8(), comment, expiryDays);
}

Entry* SshKeyManager::importKey(Database* db,
                                Group* target,
                                const QString& fileName,
                                const QByteArray& data,
                                const QString& comment,
                                int expiryDays,
                                QString* error)
{
    if (!db || !db->rootGroup()) {
        if (error) {
            *error = tr("No database.");
        }
        return nullptr;
    }
    if (data.isEmpty() || data.size() > MaxKeyFileSize) {
        if (error) {
            *error = tr("The file is empty or too large.");
        }
        return nullptr;
    }

    OpenSSHKey key;
    if (!key.parsePKCS1PEM(data)) {
        if (error) {
            *error = key.errorString().isEmpty() ? tr("This is not a private key file.") : key.errorString();
        }
        return nullptr;
    }

    if (!key.publicKey().isEmpty()) {
        for (const auto& existing : list(db)) {
            if (existing.infoAvailable && existing.sha256 == key.fingerprint()) {
                if (error) {
                    *error = tr("This key is already in the database.");
                }
                return nullptr;
            }
        }
    }

    const QString title = !comment.isEmpty() ? comment : key.comment();
    if (!comment.isEmpty() && !key.encrypted()) {
        key.setComment(comment);
    }
    return storeKey(db, target, key, data, title, expiryDays, fileName);
}

QByteArray SshKeyManager::publicKeyFile(const KeyInfo& key)
{
    return key.publicKey.isEmpty() ? QByteArray() : (key.publicKey + QLatin1Char('\n')).toUtf8();
}
