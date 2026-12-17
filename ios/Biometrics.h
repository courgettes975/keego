// KEEGO iOS: unlock with Face ID / Touch ID.
//
// The database password is kept in the iOS Keychain, in an item that only the biometric sensor can release
// ("this device only", invalidated when the enrolled faces / fingerprints change). It is opt-in, per database, and
// it never leaves the device. Nothing is stored unless the user accepts.
#pragma once

#include <QString>
#include <functional>

namespace Biometrics
{
    // Face ID or Touch ID is available and enrolled; kindName() gives "Face ID" or "Touch ID"
    bool available();
    QString kindName();

    // identifier of a database for the Keychain item (derived from its file name, never the password)
    QString idForName(const QString& databaseName);

    // Keychain access group used when storing (the App Group, so that the AutoFill extension can read it)
    void setAccessGroup(const QString& group);

    bool hasSecret(const QString& itemId);
    bool storeSecret(const QString& itemId, const QString& secret, QString* error);
    void removeSecret(const QString& itemId);

    // Asks for Face ID / Touch ID, then returns the stored secret. `done` is called on the main thread.
    void readSecret(const QString& itemId, const QString& reason,
                    std::function<void(bool ok, const QString& secret, const QString& error)> done);
} // namespace Biometrics
