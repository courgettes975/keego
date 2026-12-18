// KEEGO iOS: scan a QR code with the camera, or read one from a photo or a screenshot.
//
// The camera image is analysed on the device and never stored or sent. The photo picker needs no permission: iOS only
// gives the one picture that the user chooses.
#pragma once

#include <QString>
#include <functional>

class QWidget;

namespace QrScanner
{
    // Shows the choice (camera or photo), then calls `done` on the main thread with the text of the QR code.
    // Both strings are empty when the user cancels; `error` says why when nothing could be read.
    void scan(QWidget* parent, std::function<void(const QString& text, const QString& error)> done);

    // Reads the QR code of an image file (empty when there is none); used by the scripted tests too.
    QString decodeImageFile(const QString& path);
} // namespace QrScanner
