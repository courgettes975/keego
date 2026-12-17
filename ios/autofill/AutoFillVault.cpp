// KEEGO iOS AutoFill: read-only access to the shared database (see AutoFillVault.h).

#include "AutoFillVault.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "keys/CompositeKey.h"
#include "keys/PasswordKey.h"
#include "keys/fido2/Fido2Keyring.h"

#include <QUrl>
#include <QUuid>

bool AutoFillVault::open(const QString& path, const QString& password, QString* error)
{
    close();
    if (path.isEmpty()) {
        *error = QStringLiteral("no database shared with AutoFill");
        return false;
    }
    // public header: tells whether a KEEGO FIDO2 key is part of the key
    QString headerError;
    auto header = QSharedPointer<Database>::create();
    header->open(path, nullptr, &headerError);
    Fido2KeyData fido;
    const bool fidoRequired = Fido2KeyData::read(header->publicCustomData(), fido, nullptr);
    header.reset();

    auto key = QSharedPointer<CompositeKey>::create();
    if (fidoRequired) {
        if (!(fido.keyOnly && fido.passwordWrap.isValid())) {
            *error = QStringLiteral("this database needs a FIDO2 security key");
            return false;
        }
        QByteArray component;
        if (!Fido2Keyring::unlockWithPassword(PasswordKey(password).rawKey(), fido.passwordWrap, component)) {
            *error = QStringLiteral("incorrect recovery password");
            return false;
        }
        key->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        component.fill('\0');
    } else if (!password.isEmpty()) {
        key->addKey(QSharedPointer<PasswordKey>::create(password));
    }

    auto db = QSharedPointer<Database>::create();
    QString openError;
    if (!db->open(path, key, &openError)) {
        *error = openError;
        return false;
    }
    m_db = db;
    return true;
}

void AutoFillVault::close()
{
    m_db.reset(); // the decrypted database leaves memory
}

bool AutoFillVault::isOpen() const
{
    return !m_db.isNull();
}

QString AutoFillVault::hostOf(const QString& url)
{
    QString text = url.trimmed();
    if (text.isEmpty() || text.startsWith(QLatin1Char('{'))) {
        return {};
    }
    if (!text.contains(QLatin1String("://"))) {
        text.prepend(QStringLiteral("https://"));
    }
    QString host = QUrl(text).host().toLower();
    if (host.startsWith(QLatin1String("www."))) {
        host = host.mid(4);
    }
    return host;
}

bool AutoFillVault::hostMatches(const QString& entryHost, const QString& serviceHost)
{
    if (entryHost.isEmpty() || serviceHost.isEmpty()) {
        return false;
    }
    return entryHost == serviceHost || serviceHost.endsWith(QLatin1Char('.') + entryHost)
           || entryHost.endsWith(QLatin1Char('.') + serviceHost);
}

QList<VaultEntry> AutoFillVault::entries() const
{
    QList<VaultEntry> out;
    if (!m_db) {
        return out;
    }
    for (Entry* entry : m_db->rootGroup()->entriesRecursive(false)) {
        if (entry->isRecycled()) {
            continue;
        }
        VaultEntry item;
        item.uuid = entry->uuid().toString();
        item.title = entry->resolveMultiplePlaceholders(entry->title());
        item.username = entry->resolveMultiplePlaceholders(entry->username());
        item.url = entry->resolveMultiplePlaceholders(entry->url());
        item.host = hostOf(item.url);
        item.hasTotp = entry->hasTotp();
        out << item;
    }
    std::sort(out.begin(), out.end(), [](const VaultEntry& a, const VaultEntry& b) {
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });
    return out;
}

static Entry* findEntry(const QSharedPointer<Database>& db, const QString& uuid)
{
    return db ? db->rootGroup()->findEntryByUuid(QUuid::fromString(uuid)) : nullptr;
}

QString AutoFillVault::username(const QString& uuid) const
{
    Entry* entry = findEntry(m_db, uuid);
    return entry ? entry->resolveMultiplePlaceholders(entry->username()) : QString();
}

QString AutoFillVault::password(const QString& uuid) const
{
    Entry* entry = findEntry(m_db, uuid);
    return entry ? entry->resolveMultiplePlaceholders(entry->password()) : QString();
}

QString AutoFillVault::totp(const QString& uuid) const
{
    Entry* entry = findEntry(m_db, uuid);
    return (entry && entry->hasTotp()) ? entry->totp() : QString();
}
