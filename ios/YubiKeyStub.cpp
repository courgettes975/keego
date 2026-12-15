/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 */

// KEEGO iOS: no hardware key support on this platform (no USB / PC-SC access for apps).
// Same public API as src/keys/drivers/YubiKey.cpp, every operation reports "no key".

#include "keys/drivers/YubiKey.h"

#include <QCoreApplication>
#include <QMutexLocker>

QMutex YubiKey::s_interfaceMutex;
YubiKey* YubiKey::m_instance(nullptr);

YubiKey::YubiKey() = default;

YubiKey* YubiKey::instance()
{
    if (!m_instance) {
        m_instance = new YubiKey();
    }
    return m_instance;
}

bool YubiKey::isInitialized()
{
    return false;
}

bool YubiKey::findValidKeys()
{
    m_connectedKeys = 0;
    m_usbKeys.clear();
    m_pcscKeys.clear();
    emit detectComplete(false);
    return false;
}

void YubiKey::findValidKeysAsync()
{
    findValidKeys();
}

YubiKey::KeyMap YubiKey::foundKeys()
{
    return {};
}

int YubiKey::connectedKeys()
{
    return 0;
}

QString YubiKey::errorMessage()
{
    return QCoreApplication::translate("YubiKey", "Hardware keys are not supported on iOS.");
}

YubiKey::ChallengeResult YubiKey::challenge(YubiKeySlot, const QByteArray&, Botan::secure_vector<char>&)
{
    m_error = errorMessage();
    return ChallengeResult::YCR_KEYNOTFOUND;
}

bool YubiKey::testChallenge(YubiKeySlot, bool* wouldBlock)
{
    if (wouldBlock) {
        *wouldBlock = false;
    }
    return false;
}
