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

#include "DuplicateFinder.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/Metadata.h"

#include <QCryptographicHash>
#include <QHash>
#include <QUrl>

QString DuplicateFinder::normalizeUrl(const QString& url)
{
    QString text = url.trimmed();
    if (text.isEmpty()) {
        return {};
    }

    QUrl parsed = QUrl::fromUserInput(text);
    if (!parsed.isValid() || parsed.host().isEmpty()) {
        return text.toLower();
    }

    QString host = parsed.host().toLower();
    if (host.startsWith(QStringLiteral("www."))) {
        host.remove(0, 4);
    }
    QString result = host;
    // Keep non-default ports: two services on different ports are different accounts
    if (parsed.port() > 0 && parsed.port() != 80 && parsed.port() != 443) {
        result += QLatin1Char(':') + QString::number(parsed.port());
    }
    QString path = parsed.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    result += path;
    if (parsed.hasQuery()) {
        result += QLatin1Char('?') + parsed.query();
    }
    return result.toLower();
}

QList<DuplicateFinder::Group> DuplicateFinder::find(const Database* db)
{
    return find(db, Options());
}

QList<DuplicateFinder::Group> DuplicateFinder::find(const Database* db, const Options& options)
{
    QList<Group> result;
    if (!db || !db->rootGroup()) {
        return result;
    }

    QHash<QByteArray, QList<Entry*>> buckets;
    QList<QByteArray> order; // keeps the result order stable (database order of first occurrence)

    const auto entries = db->rootGroup()->entriesRecursive(false);
    for (Entry* entry : entries) {
        if (entry->isRecycled()) {
            continue;
        }
        QByteArray key = entry->title().trimmed().toLower().toUtf8();
        key += '\0';
        key += entry->username().trimmed().toLower().toUtf8();
        key += '\0';
        key += normalizeUrl(entry->url()).toUtf8();
        if (options.requirePassword) {
            key += '\0';
            key += QCryptographicHash::hash(entry->password().toUtf8(), QCryptographicHash::Sha256);
        }

        // Entries with no title, user name and address carry no identity: do not group them
        if (entry->title().trimmed().isEmpty() && entry->username().trimmed().isEmpty()
            && entry->url().trimmed().isEmpty()) {
            continue;
        }

        if (!buckets.contains(key)) {
            order << key;
        }
        buckets[key].append(entry);
    }

    for (const auto& key : order) {
        const auto& list = buckets[key];
        if (list.size() < 2) {
            continue;
        }
        Group group;
        group.entries = list;
        group.suggestedKeep = list.first();
        for (Entry* entry : list) {
            if (entry->timeInfo().lastModificationTime() > group.suggestedKeep->timeInfo().lastModificationTime()) {
                group.suggestedKeep = entry;
            }
        }
        result.append(group);
    }
    return result;
}

bool DuplicateFinder::permanentDeletion(const Database* db)
{
    return db && db->metadata() && !db->metadata()->recycleBinEnabled();
}

int DuplicateFinder::recycleExtras(Database* db, const Group& group, Entry* keep)
{
    if (!db || !keep || !group.entries.contains(keep) || keep->database() != db) {
        return 0;
    }
    int count = 0;
    // Copy first: recycling changes the entries' groups
    const auto entries = group.entries;
    for (Entry* entry : entries) {
        if (entry != keep && entry->database() == db) {
            db->recycleEntry(entry);
            ++count;
        }
    }
    return count;
}
