// KEEGO iOS: storage shared between the app and its AutoFill extension (App Group).
//
// AutoFill is opt-in. When the user turns it on, the app keeps an encrypted copy of the database (the .kdbx file
// itself, never decrypted data) in the App Group container, so that the AutoFill extension can open it with the
// same password or Face ID. The copy is refreshed each time the app unlocks or saves the database, and deleted
// when AutoFill is turned off. Without the App Group entitlement (free Apple account) nothing is available.
#pragma once

#include <QString>

namespace SharedStore
{
    QString groupId();
    bool available(); // the App Group container exists (entitlement present)

    bool autofillEnabled();
    void setAutofillEnabled(bool on);

    // encrypted database for AutoFill
    bool publishDatabase(const QString& path, const QString& displayName, QString* error);
    void removeDatabase();
    QString databasePath(); // empty when there is none
    QString databaseName();
} // namespace SharedStore
