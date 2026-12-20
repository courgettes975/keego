// KEEGO iOS: full-screen lists that go with the main pages: trash, entry history, password health.
// Everything stays in memory and on this device. A password is never shown or logged by these screens.
#ifndef KEEGO_IOS_EXTRASCREENS_H
#define KEEGO_IOS_EXTRASCREENS_H

class Database;
class Entry;
class QWidget;

namespace ExtraScreens
{
    // Deleted entries: restore one, delete it for good, or empty the trash. Returns true if the database changed.
    bool trash(QWidget* parent, Database* db);

    // Earlier versions of one entry: restore one (the current version goes to the history). True if it changed.
    bool history(QWidget* parent, Entry* entry);

    // Weak, reused and old passwords, by title only. Read only.
    void health(QWidget* parent, Database* db);

    // Number of entries in the trash
    int trashCount(Database* db);
} // namespace ExtraScreens

#endif // KEEGO_IOS_EXTRASCREENS_H
