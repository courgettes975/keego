// KEEGO iOS: storage shared between the app and its AutoFill extension (see SharedStore.h).

#include "SharedStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#import <Foundation/Foundation.h>

#ifndef KEEGO_APP_GROUP_ID
#define KEEGO_APP_GROUP_ID "group.com.keego.mobile"
#endif

namespace
{
    QString containerDir()
    {
        NSURL* url = [[NSFileManager defaultManager]
            containerURLForSecurityApplicationGroupIdentifier:SharedStore::groupId().toNSString()];
        return url ? QString::fromNSString(url.path) : QString();
    }

    QString autofillDir()
    {
        const QString base = containerDir();
        return base.isEmpty() ? QString() : base + QStringLiteral("/autofill");
    }

    void protect(const QString& path)
    {
        NSString* nsPath = path.toNSString();
        [[NSFileManager defaultManager] setAttributes:@{NSFileProtectionKey : NSFileProtectionComplete}
                                         ofItemAtPath:nsPath
                                                error:nil];
        [[NSURL fileURLWithPath:nsPath] setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    }
} // namespace

QString SharedStore::groupId()
{
    return QStringLiteral(KEEGO_APP_GROUP_ID);
}

bool SharedStore::available()
{
    return !containerDir().isEmpty();
}

bool SharedStore::autofillEnabled()
{
    const QString dir = autofillDir();
    return !dir.isEmpty() && QFile::exists(dir + QStringLiteral("/enabled"));
}

void SharedStore::setAutofillEnabled(bool on)
{
    const QString dir = autofillDir();
    if (dir.isEmpty()) {
        return;
    }
    if (on) {
        QDir().mkpath(dir);
        QFile marker(dir + QStringLiteral("/enabled"));
        marker.open(QIODevice::WriteOnly);
    } else {
        QDir(dir).removeRecursively(); // the shared copy of the database goes too
    }
}

bool SharedStore::publishDatabase(const QString& path, const QString& displayName, QString* error)
{
    const QString dir = autofillDir();
    if (dir.isEmpty() || !autofillEnabled()) {
        return false;
    }
    const QString target = dir + QStringLiteral("/database.kdbx");
    const QString temp = target + QStringLiteral(".new");
    QFile::remove(temp);
    if (!QFile::copy(path, temp)) {
        if (error) {
            *error = QStringLiteral("cannot copy the database for AutoFill");
        }
        return false;
    }
    QFile::remove(target);
    if (!QFile::rename(temp, target)) {
        QFile::remove(temp);
        if (error) {
            *error = QStringLiteral("cannot replace the AutoFill copy");
        }
        return false;
    }
    protect(target);
    QFile name(dir + QStringLiteral("/name.txt"));
    if (name.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        name.write(displayName.toUtf8());
    }
    return true;
}

void SharedStore::removeDatabase()
{
    const QString dir = autofillDir();
    if (!dir.isEmpty()) {
        QFile::remove(dir + QStringLiteral("/database.kdbx"));
        QFile::remove(dir + QStringLiteral("/name.txt"));
    }
}

QString SharedStore::databasePath()
{
    const QString dir = autofillDir();
    const QString path = dir + QStringLiteral("/database.kdbx");
    return (!dir.isEmpty() && QFile::exists(path)) ? path : QString();
}

QString SharedStore::databaseName()
{
    QFile name(autofillDir() + QStringLiteral("/name.txt"));
    return name.open(QIODevice::ReadOnly) ? QString::fromUtf8(name.readAll()) : QString();
}
