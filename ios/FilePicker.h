// KEEGO iOS: Files picker.
//
// iOS only lets the app read the chosen file while a temporary security-scoped access is active ("Operation not
// permitted" otherwise), and some file providers refuse the picker's "copy" mode. The file is therefore opened in
// place and copied at once, during that access, into the app's private temporary folder. The copy is encrypted data
// only (a .kdbx or a key file).
#pragma once

#include <QString>
#include <functional>

class QWidget;

namespace FilePicker
{
    // Opens the Files picker (OneDrive appears there when its app is installed). `done` is called on the main
    // thread with the path of the private copy; both strings are empty when the user cancels, and `error` says why
    // the copy failed.
    void pick(QWidget* parent, std::function<void(const QString& path, const QString& error)> done);
} // namespace FilePicker

namespace FilePicker
{
    // Sends a copy of a local file to a place chosen in the Files picker (OneDrive...). The user chooses the folder
    // and confirms "Replace" if the file already exists. `done(true)` when the file was delivered, false when the
    // user cancelled.
    void exportFile(QWidget* parent, const QString& path, std::function<void(bool)> done);

    // Local files kept by the app: readable only while the device is unlocked, left out of device backups.
    void protectLocalFile(const QString& path);
} // namespace FilePicker
