// KEEGO iOS: copy a secret so that it can be pasted in another app, and expires by itself.
//
// The value goes on the iOS clipboard as plain text. It stays on this device (it is not offered to the user's other
// devices through Universal Clipboard), and iOS itself removes it after the delay chosen in the settings, even when
// KEEGO is in the background or closed by then.
#pragma once

#include <QString>

namespace SecureClipboard
{
    // expireSeconds <= 0: the value stays until something else is copied
    void copy(const QString& text, int expireSeconds);
} // namespace SecureClipboard
