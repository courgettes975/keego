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

#ifndef KEEGO_DUPLICATEFINDER_H
#define KEEGO_DUPLICATEFINDER_H

#include <QList>
#include <QString>

class Database;
class Entry;

/**
 * Finds entries that describe the same account (same title, user name and address) and removes the extra
 * copies. Read-only until recycleExtras() is called. Entries of the recycle bin are never considered.
 *
 * Two entries are duplicates when their normalised keys are equal:
 *   title (trimmed, case-insensitive) + user name (trimmed, case-insensitive) + address
 * The address is compared without scheme (http/https), without "www.", without fragment and trailing "/".
 * Placeholders such as {REF:...} are not resolved: the stored text is compared.
 * With requirePassword, entries must also have the same password (compared through a hash; the password is
 * never copied into a result, a log or a message).
 */
class DuplicateFinder
{
public:
    struct Options
    {
        bool requirePassword = false;
    };

    struct Group
    {
        QList<Entry*> entries; // at least two, in database order
        Entry* suggestedKeep = nullptr; // most recently modified entry
    };

    // Two overloads instead of a default argument: clang rejects `= Options()` for a nested struct whose
    // members have default initializers (the enclosing class is still incomplete there).
    static QList<Group> find(const Database* db);
    static QList<Group> find(const Database* db, const Options& options);

    /** Normalised address used for comparison (exposed for tests). */
    static QString normalizeUrl(const QString& url);

    /**
     * Moves every entry of the group except `keep` to the recycle bin and returns how many were moved.
     * If the database has no recycle bin enabled, they are DELETED: check permanentDeletion() first.
     */
    static int recycleExtras(Database* db, const Group& group, Entry* keep);

    /** True when recycleExtras() would delete entries for good (recycle bin disabled). */
    static bool permanentDeletion(const Database* db);
};

#endif // KEEGO_DUPLICATEFINDER_H
