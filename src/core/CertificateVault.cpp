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

#include "CertificateVault.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/EntryAttributes.h"
#include "core/Group.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace
{
    QString tr(const char* text)
    {
        return QCoreApplication::translate("CertificateVault", text);
    }

    QString isoUtc(const QDateTime& dt)
    {
        return dt.toUTC().toString(Qt::ISODate);
    }

    QDateTime fromIso(const QString& s)
    {
        return QDateTime::fromString(s, Qt::ISODate).toUTC();
    }

    Group* vaultGroup(Database* db)
    {
        const QString name = tr("Certificates");
        auto* root = db->rootGroup();
        if (auto* existing = root->findChildByName(name)) {
            return existing;
        }
        auto* group = new Group();
        group->setName(name);
        group->setParent(root);
        return group;
    }
} // namespace

QString CertificateVault::markerAttribute()
{
    return QStringLiteral("KEEGO.Certificate");
}

QString CertificateVault::attribute(const char* name)
{
    return QStringLiteral("KEEGO.Certificate.") + QString::fromLatin1(name);
}

bool CertificateVault::isVaultEntry(const Entry* entry)
{
    return entry && entry->attributes()->value(markerAttribute()) == QLatin1String("1");
}

Entry* CertificateVault::importData(Database* db,
                                    Group* target,
                                    const QString& fileName,
                                    const QByteArray& data,
                                    const QString& password,
                                    QString* error)
{
    if (!db || !db->rootGroup()) {
        if (error) {
            *error = tr("No database.");
        }
        return nullptr;
    }
    if (!CertificateParser::isSupportedFileName(fileName)) {
        if (error) {
            *error = tr("Unsupported file type (expected .p12, .pfx, .pem, .cer, .crt or .der).");
        }
        return nullptr;
    }

    QString parseError;
    const auto certs = CertificateParser::parse(data, password, &parseError);
    const CertificateInfo* info = CertificateParser::primary(certs);
    if (!info) {
        if (error) {
            *error = parseError.isEmpty() ? tr("No certificate found.") : parseError;
        }
        return nullptr;
    }

    // Refuse a second copy of the same certificate
    for (const auto& item : items(db)) {
        if (item.info.sha256 == info->sha256) {
            if (error) {
                *error = tr("This certificate is already in the vault.");
            }
            return nullptr;
        }
    }

    auto* entry = new Entry();
    entry->setGroup(target ? target : vaultGroup(db));
    const QString baseName = QFileInfo(fileName).fileName();
    entry->setTitle(info->commonName.isEmpty() ? baseName : info->commonName);
    entry->setTags(QStringLiteral("certificate"));

    auto* attrs = entry->attributes();
    attrs->set(markerAttribute(), QStringLiteral("1"));
    attrs->set(attribute("Subject"), info->subject);
    attrs->set(attribute("Issuer"), info->issuer);
    attrs->set(attribute("Serial"), info->serialNumber);
    attrs->set(attribute("SHA256"), info->sha256);
    attrs->set(attribute("NotBefore"), isoUtc(info->notBefore));
    attrs->set(attribute("NotAfter"), isoUtc(info->notAfter));
    attrs->set(attribute("Format"), info->format);
    attrs->set(attribute("HasPrivateKey"), info->hasPrivateKey ? QStringLiteral("1") : QStringLiteral("0"));
    attrs->set(attribute("File"), baseName);

    entry->attachments()->set(baseName, data);
    if (!password.isEmpty() && info->format == QLatin1String("PKCS#12")) {
        entry->setPassword(password); // the file password, kept with the file
    }
    entry->setExpires(true);
    entry->setExpiryTime(info->notAfter);
    return entry;
}

Entry* CertificateVault::importFile(Database* db, Group* target, const QString& path, const QString& password, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = tr("Cannot open the file.");
        }
        return nullptr;
    }
    if (file.size() > CertificateParser::MaxFileSize) {
        if (error) {
            *error = tr("The file is empty or too large.");
        }
        return nullptr;
    }
    return importData(db, target, path, file.readAll(), password, error);
}

QList<CertificateVault::Item> CertificateVault::items(const Database* db)
{
    QList<Item> result;
    if (!db || !db->rootGroup()) {
        return result;
    }
    for (Entry* entry : db->rootGroup()->entriesRecursive(false)) {
        if (!isVaultEntry(entry) || entry->isRecycled()) {
            continue;
        }
        const auto* a = entry->attributes();
        Item item;
        item.entry = entry;
        item.info.subject = a->value(attribute("Subject"));
        item.info.issuer = a->value(attribute("Issuer"));
        item.info.serialNumber = a->value(attribute("Serial"));
        item.info.sha256 = a->value(attribute("SHA256"));
        item.info.notBefore = fromIso(a->value(attribute("NotBefore")));
        item.info.notAfter = fromIso(a->value(attribute("NotAfter")));
        item.info.format = a->value(attribute("Format"));
        item.info.hasPrivateKey = a->value(attribute("HasPrivateKey")) == QLatin1String("1");
        item.info.commonName = entry->title();
        if (item.info.isValid()) {
            result << item;
        }
    }
    std::sort(result.begin(), result.end(), [](const Item& x, const Item& y) { return x.info.notAfter < y.info.notAfter; });
    return result;
}

QList<CertificateVault::Item> CertificateVault::expiring(const Database* db, int days, const QDateTime& now)
{
    QList<Item> result;
    for (const auto& item : items(db)) {
        if (item.info.daysLeft(now) <= days) {
            result << item;
        }
    }
    return result;
}
