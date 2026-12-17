// KEEGO iOS AutoFill: read-only access to the shared database from the extension.
#pragma once

#include <QList>
#include <QSharedPointer>
#include <QString>

class Database;

struct VaultEntry
{
    QString uuid;
    QString title;
    QString username;
    QString url;
    QString host;
    bool hasTotp = false;
};

class AutoFillVault
{
public:
    // same rules as the app: the password, or the recovery password of a KEEGO FIDO2 database
    bool open(const QString& path, const QString& password, QString* error);
    void close();
    bool isOpen() const;

    QList<VaultEntry> entries() const; // not in the trash, sorted by title
    QString username(const QString& uuid) const;
    QString password(const QString& uuid) const;
    QString totp(const QString& uuid) const;

    static QString hostOf(const QString& url);
    // "accounts.google.com" matches an entry for "google.com", and the other way round
    static bool hostMatches(const QString& entryHost, const QString& serviceHost);

private:
    QSharedPointer<Database> m_db;
};
