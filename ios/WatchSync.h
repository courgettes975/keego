// KEEGO iOS: sends the one-time code accounts to the KEEGO app on the Apple Watch (WatchConnectivity).
//
// Only what the watch needs to show a code goes through: title, user name and the secret key of the
// one-time code. Never a password, never the database. Off by default (Settings, Apple Watch). WatchConnectivity
// delivers the data over the encrypted link between the iPhone and its paired watch; KEEGO uses no network.

#ifndef KEEGO_IOS_WATCHSYNC_H
#define KEEGO_IOS_WATCHSYNC_H

#include <QByteArray>
#include <QString>
#include <functional>

namespace WatchSync
{
    struct State
    {
        bool supported = false; // false on iPad (no Apple Watch link)
        bool activated = false; // the session with the watch is up
        bool paired = false;    // an Apple Watch is paired with this iPhone
        bool installed = false; // KEEGO is installed on that watch
    };

    // Starts the session. `onChange` is called on the main thread when the watch state changes.
    void start(std::function<void()> onChange);

    State state();

    // Sends the whole list as JSON (an empty list "[]" erases the watch). false when it could not be sent.
    bool push(const QByteArray& json, QString* error = nullptr);

    // The user's choice, off by default.
    bool enabled();
    void setEnabled(bool on);

    // A sentence for the Settings screen.
    QString describe(const State& state);
}

#endif // KEEGO_IOS_WATCHSYNC_H
