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
#include "core/Metadata.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

#include <botan/pem.h>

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
        group->setUuid(QUuid::createUuid());
        group->setName(name);
        group->setParent(root);
        return group;
    }

    bool contains(const Database* db, const QString& sha256)
    {
        for (const auto& item : CertificateVault::items(db)) {
            if (item.info.sha256 == sha256) {
                return true;
            }
        }
        return false;
    }

    Entry* createEntry(Database* db,
                       Group* target,
                       const QString& baseName,
                       const CertificateInfo& info,
                       const QByteArray& data,
                       const QString& password)
    {
        auto* entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setGroup(target ? target : vaultGroup(db));
        entry->setTitle(info.commonName.isEmpty() ? baseName : info.commonName);
        entry->setTags(QStringLiteral("certificate"));

        auto* attrs = entry->attributes();
        attrs->set(CertificateVault::markerAttribute(), QStringLiteral("1"));
        attrs->set(CertificateVault::attribute("Subject"), info.subject);
        attrs->set(CertificateVault::attribute("Issuer"), info.issuer);
        attrs->set(CertificateVault::attribute("Serial"), info.serialNumber);
        attrs->set(CertificateVault::attribute("SHA256"), info.sha256);
        attrs->set(CertificateVault::attribute("NotBefore"), isoUtc(info.notBefore));
        attrs->set(CertificateVault::attribute("NotAfter"), isoUtc(info.notAfter));
        attrs->set(CertificateVault::attribute("Format"), info.format);
        attrs->set(CertificateVault::attribute("HasPrivateKey"),
                   info.hasPrivateKey ? QStringLiteral("1") : QStringLiteral("0"));
        attrs->set(CertificateVault::attribute("File"), baseName);

        entry->attachments()->set(baseName, data);
        if (!password.isEmpty() && info.format == QLatin1String("PKCS#12")) {
            entry->setPassword(password); // the file password, kept with the file
        }
        entry->setExpires(true);
        entry->setExpiryTime(info.notAfter);
        return entry;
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
    if (contains(db, info->sha256)) {
        if (error) {
            *error = tr("This certificate is already in the vault.");
        }
        return nullptr;
    }
    return createEntry(db, target, QFileInfo(fileName).fileName(), *info, data, password);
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

CertificateVault::BundleResult CertificateVault::importBundle(Database* db,
                                                              Group* target,
                                                              const QString& fileName,
                                                              const QByteArray& data,
                                                              const QString& password)
{
    BundleResult result;
    if (!db || !db->rootGroup()) {
        result.error = tr("No database.");
        return result;
    }
    QString parseError;
    const auto certs = CertificateParser::parse(data, password, &parseError);
    if (certs.isEmpty()) {
        result.error = parseError.isEmpty() ? tr("No certificate found.") : parseError;
        return result;
    }

    // A file with a private key, a PKCS#12 file or a single certificate is kept whole, as one entry
    const bool keepWhole = certs.size() == 1 || std::any_of(certs.begin(), certs.end(), [](const CertificateInfo& c) {
                               return c.hasPrivateKey || c.format == QLatin1String("PKCS#12");
                           });
    if (keepWhole) {
        QString error;
        if (auto* entry = importData(db, target, fileName, data, password, &error)) {
            result.entries << entry;
            result.imported = 1;
        } else if (error == tr("This certificate is already in the vault.")) {
            result.duplicates = 1;
        } else {
            result.error = error;
        }
        return result;
    }

    // A chain or bundle without private key: one entry per certificate, each with its own PEM file
    for (const auto& info : certs) {
        if (contains(db, info.sha256)) {
            ++result.duplicates;
            continue;
        }
        const QByteArray pem = QByteArray::fromStdString(
            Botan::PEM_Code::encode(reinterpret_cast<const uint8_t*>(info.der.constData()),
                                    static_cast<size_t>(info.der.size()),
                                    "CERTIFICATE"));
        QString name = info.commonName.isEmpty() ? info.sha256.left(8).remove(QLatin1Char(':')) : info.commonName;
        name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
        result.entries << createEntry(db, target, name + QStringLiteral(".pem"), info, pem, {});
        ++result.imported;
    }
    return result;
}

QString CertificateVault::defaultName(const Entry* entry)
{
    if (!isVaultEntry(entry)) {
        return {};
    }
    static const QRegularExpression commonName(QStringLiteral("(?:^|,)\\s*CN=([^,]+)"),
                                               QRegularExpression::CaseInsensitiveOption);
    const auto match = commonName.match(entry->attributes()->value(attribute("Subject")));
    if (match.hasMatch()) {
        QString cn = match.captured(1).trimmed();
        if (cn.size() >= 2 && cn.startsWith(QLatin1Char('"')) && cn.endsWith(QLatin1Char('"'))) {
            cn = cn.mid(1, cn.size() - 2).trimmed(); // the subject stores a CN with spaces between quotes
        }
        if (!cn.isEmpty()) {
            return cn;
        }
    }
    const QString fileName = entry->attributes()->value(attribute("File"));
    return fileName.isEmpty() ? tr("Certificate") : fileName;
}

bool CertificateVault::setNameAndDescription(Entry* entry, const QString& name, const QString& description)
{
    if (!isVaultEntry(entry) || entry->isRecycled()) {
        return false;
    }
    // a title is one line
    QString newName = name;
    newName.replace(QRegularExpression(QStringLiteral("[\\r\\n]+")), QStringLiteral(" "));
    newName = newName.trimmed();
    if (newName.isEmpty()) {
        newName = defaultName(entry);
    }
    const QString newDescription = description.trimmed();
    if (entry->title() == newName && entry->notes().trimmed() == newDescription) {
        return true; // nothing to change: no new history version
    }
    entry->beginUpdate();
    entry->setTitle(newName);
    entry->setNotes(newDescription);
    entry->endUpdate();
    return true;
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
        item.description = entry->notes();
        if (item.info.isValid()) {
            result << item;
        }
    }
    std::sort(result.begin(), result.end(), [](const Item& x, const Item& y) { return x.info.notAfter < y.info.notAfter; });
    return result;
}

bool CertificateVault::remove(Database* db, Entry* entry)
{
    if (!db || !entry || !isVaultEntry(entry) || entry->isRecycled() || !db->rootGroup()
        || db->rootGroup()->findEntryByUuid(entry->uuid()) != entry) {
        return false;
    }
    db->recycleEntry(entry);
    return true;
}

bool CertificateVault::deletesPermanently(const Database* db)
{
    return db && db->metadata() && !db->metadata()->recycleBinEnabled();
}

QString CertificateVault::storedFileName(const Entry* entry)
{
    if (!isVaultEntry(entry)) {
        return {};
    }
    const QString name = entry->attributes()->value(attribute("File"));
    if (entry->attachments()->hasKey(name)) {
        return name;
    }
    const auto keys = entry->attachments()->keys();
    return keys.size() == 1 ? keys.first() : QString(); // renamed by hand: only an unambiguous single file
}

bool CertificateVault::storedFileHasPrivateKey(const Entry* entry)
{
    return isVaultEntry(entry) && entry->attributes()->value(attribute("HasPrivateKey")) == QLatin1String("1");
}

QByteArray CertificateVault::exportData(const Entry* entry, ExportFormat format, QString* error)
{
    auto fail = [error](const QString& message) {
        if (error) {
            *error = message;
        }
        return QByteArray();
    };
    if (!isVaultEntry(entry)) {
        return fail(tr("This entry is not a certificate of the vault."));
    }
    const QString name = storedFileName(entry);
    const QByteArray data = name.isEmpty() ? QByteArray() : entry->attachments()->value(name);
    if (data.isEmpty()) {
        return fail(tr("The certificate file is missing from the entry."));
    }
    if (format == ExportFormat::Original) {
        return data;
    }

    QString parseError;
    const auto certs = CertificateParser::parse(data, entry->password(), &parseError);
    const QString sha256 = entry->attributes()->value(attribute("SHA256"));
    for (const auto& info : certs) {
        if (info.sha256 != sha256 || info.der.isEmpty()) {
            continue;
        }
        if (format == ExportFormat::Der) {
            return info.der;
        }
        return QByteArray::fromStdString(Botan::PEM_Code::encode(
            reinterpret_cast<const uint8_t*>(info.der.constData()), static_cast<size_t>(info.der.size()), "CERTIFICATE"));
    }
    if (certs.isEmpty()) {
        return fail(parseError.isEmpty() ? tr("The certificate file cannot be read.") : parseError);
    }
    // the file no longer holds the certificate described by the entry (attachment replaced by hand)
    return fail(tr("The stored file does not contain the certificate of this entry."));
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
