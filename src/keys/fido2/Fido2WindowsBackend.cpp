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

#include "Fido2WindowsBackend.h"

#ifdef Q_OS_WIN

#include <QCoreApplication>

#include <iterator>

#include <windows.h>

#include <webauthn.h>

#include "crypto/Random.h"

namespace
{
    constexpr DWORD TimeoutMs = 90000;

    // webauthn.dll is resolved at run time from the Windows system directory ONLY. A static import would
    // search the application folder first, so a webauthn.dll dropped next to KEEGO.exe (for instance on a
    // shared USB stick) would be loaded instead of the real one (DLL search-order hijacking).
    struct WebAuthnApi
    {
        HMODULE module = nullptr;
        decltype(&WebAuthNGetApiVersionNumber) getApiVersion = nullptr;
        decltype(&WebAuthNAuthenticatorMakeCredential) makeCredential = nullptr;
        decltype(&WebAuthNAuthenticatorGetAssertion) getAssertion = nullptr;
        decltype(&WebAuthNFreeCredentialAttestation) freeAttestation = nullptr;
        decltype(&WebAuthNFreeAssertion) freeAssertion = nullptr;
        decltype(&WebAuthNGetErrorName) getErrorName = nullptr;

        bool ok() const
        {
            return module && getApiVersion && makeCredential && getAssertion && freeAttestation && freeAssertion
                   && getErrorName;
        }
    };

    const WebAuthnApi& api()
    {
        static const WebAuthnApi loaded = [] {
            WebAuthnApi a;
            a.module = LoadLibraryExW(L"webauthn.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (a.module) {
                const auto get = [&a](const char* name) { return GetProcAddress(a.module, name); };
                a.getApiVersion = reinterpret_cast<decltype(a.getApiVersion)>(get("WebAuthNGetApiVersionNumber"));
                a.makeCredential =
                    reinterpret_cast<decltype(a.makeCredential)>(get("WebAuthNAuthenticatorMakeCredential"));
                a.getAssertion = reinterpret_cast<decltype(a.getAssertion)>(get("WebAuthNAuthenticatorGetAssertion"));
                a.freeAttestation =
                    reinterpret_cast<decltype(a.freeAttestation)>(get("WebAuthNFreeCredentialAttestation"));
                a.freeAssertion = reinterpret_cast<decltype(a.freeAssertion)>(get("WebAuthNFreeAssertion"));
                a.getErrorName = reinterpret_cast<decltype(a.getErrorName)>(get("WebAuthNGetErrorName"));
            }
            return a;
        }();
        return loaded;
    }

    QString tr(const char* s)
    {
        return QCoreApplication::translate("Fido2WindowsBackend", s);
    }

    QString describe(HRESULT hr)
    {
        if (hr == NTE_USER_CANCELLED || hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
            return tr("The operation was cancelled.");
        }
        if (hr == NTE_NOT_FOUND || hr == NTE_NOT_SUPPORTED) {
            return tr("No compatible FIDO2 key was found, or it does not know this credential.");
        }
        if (hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT)) {
            return tr("The FIDO2 key did not respond in time.");
        }
        const auto* name = api().ok() ? api().getErrorName(hr) : nullptr;
        return tr("Windows WebAuthn error %1 (0x%2).")
            .arg(name ? QString::fromWCharArray(name) : QStringLiteral("?"))
            .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
    }

    // Minimal client data JSON. We are both the client and the relying party and never verify the
    // attestation or assertion signature (only the hmac-secret output matters), so the challenge only
    // needs to be fresh.
    QByteArray clientData(const char* type, const QString& rpId)
    {
        const auto challenge = randomGen()->randomArray(32).toBase64(QByteArray::Base64UrlEncoding
                                                                      | QByteArray::OmitTrailingEquals);
        return QByteArray("{\"type\":\"") + type + "\",\"challenge\":\"" + challenge + "\",\"origin\":\"https://"
               + rpId.toUtf8() + "\"}";
    }

    HWND owner(quintptr parent)
    {
        if (parent) {
            return reinterpret_cast<HWND>(parent);
        }
        auto fg = GetForegroundWindow();
        return fg ? fg : GetDesktopWindow();
    }
} // namespace

Fido2WindowsBackend::Fido2WindowsBackend(quintptr parentWindow, bool requireUserVerification)
    : m_parent(parentWindow)
    , m_requireUv(requireUserVerification)
{
}

QString Fido2WindowsBackend::loadedLibraryPath()
{
    if (!api().module) {
        return {};
    }
    wchar_t path[MAX_PATH * 2] = {};
    const DWORD len = GetModuleFileNameW(api().module, path, static_cast<DWORD>(std::size(path)));
    return len ? QString::fromWCharArray(path, static_cast<int>(len)) : QString();
}

bool Fido2WindowsBackend::isAvailable(QString* error) const
{
    if (!api().ok()) {
        if (error) {
            *error = tr("The Windows WebAuthn library (webauthn.dll) is not available on this system.");
        }
        return false;
    }
    // Raw hmac-secret salts need WebAuthn API version 6 (get-assertion options v6)
    if (api().getApiVersion() < WEBAUTHN_API_VERSION_6) {
        if (error) {
            *error = tr("This version of Windows is too old for FIDO2 hmac-secret (WebAuthn API 6 is required).");
        }
        return false;
    }
    return true;
}

bool Fido2WindowsBackend::makeCredential(const QString& rpId,
                                         const QString& userLabel,
                                         QByteArray& credentialId,
                                         QString* error)
{
    credentialId.clear();
    if (!isAvailable(error)) {
        return false;
    }

    const auto rpIdW = rpId.toStdWString();
    const auto labelW = userLabel.toStdWString();
    auto userId = randomGen()->randomArray(16);
    const auto json = clientData("webauthn.create", rpId);

    WEBAUTHN_RP_ENTITY_INFORMATION rp = {
        WEBAUTHN_RP_ENTITY_INFORMATION_CURRENT_VERSION, rpIdW.c_str(), L"KEEGO", nullptr};
    WEBAUTHN_USER_ENTITY_INFORMATION user = {WEBAUTHN_USER_ENTITY_INFORMATION_CURRENT_VERSION,
                                             static_cast<DWORD>(userId.size()),
                                             reinterpret_cast<PBYTE>(userId.data()),
                                             labelW.c_str(),
                                             nullptr,
                                             labelW.c_str()};
    WEBAUTHN_COSE_CREDENTIAL_PARAMETER cp = {WEBAUTHN_COSE_CREDENTIAL_PARAMETER_CURRENT_VERSION,
                                             WEBAUTHN_CREDENTIAL_TYPE_PUBLIC_KEY,
                                             WEBAUTHN_COSE_ALGORITHM_ECDSA_P256_WITH_SHA256};
    WEBAUTHN_COSE_CREDENTIAL_PARAMETERS cps = {1, &cp};
    WEBAUTHN_CLIENT_DATA cd = {WEBAUTHN_CLIENT_DATA_CURRENT_VERSION,
                               static_cast<DWORD>(json.size()),
                               reinterpret_cast<PBYTE>(const_cast<char*>(json.constData())),
                               WEBAUTHN_HASH_ALGORITHM_SHA_256};

    BOOL enable = TRUE;
    WEBAUTHN_EXTENSION ext = {WEBAUTHN_EXTENSIONS_IDENTIFIER_HMAC_SECRET, sizeof(enable), &enable};

    WEBAUTHN_AUTHENTICATOR_MAKE_CREDENTIAL_OPTIONS options;
    ZeroMemory(&options, sizeof(options));
    options.dwVersion = WEBAUTHN_AUTHENTICATOR_MAKE_CREDENTIAL_OPTIONS_CURRENT_VERSION;
    options.dwTimeoutMilliseconds = TimeoutMs;
    options.Extensions.cExtensions = 1;
    options.Extensions.pExtensions = &ext;
    options.dwAuthenticatorAttachment = WEBAUTHN_AUTHENTICATOR_ATTACHMENT_CROSS_PLATFORM;
    options.bRequireResidentKey = FALSE; // nothing is stored on the key
    options.dwUserVerificationRequirement =
        m_requireUv ? WEBAUTHN_USER_VERIFICATION_REQUIRED : WEBAUTHN_USER_VERIFICATION_ANY;
    options.dwAttestationConveyancePreference = WEBAUTHN_ATTESTATION_CONVEYANCE_PREFERENCE_NONE;

    PWEBAUTHN_CREDENTIAL_ATTESTATION attestation = nullptr;
    const HRESULT hr =
        api().makeCredential(owner(m_parent), &rp, &user, &cps, &cd, &options, &attestation);
    if (FAILED(hr) || !attestation) {
        if (error) {
            *error = describe(FAILED(hr) ? hr : E_FAIL);
        }
        return false;
    }
    credentialId = QByteArray(reinterpret_cast<const char*>(attestation->pbCredentialId),
                              static_cast<int>(attestation->cbCredentialId));
    api().freeAttestation(attestation);
    return !credentialId.isEmpty();
}

bool Fido2WindowsBackend::hmacSecret(const QString& rpId,
                                     const QByteArray& credentialId,
                                     const QByteArray& salt,
                                     QByteArray& secret,
                                     QString* error)
{
    secret.clear();
    if (!isAvailable(error)) {
        return false;
    }
    if (salt.size() != WEBAUTHN_CTAP_ONE_HMAC_SECRET_LENGTH || credentialId.isEmpty()) {
        if (error) {
            *error = tr("Invalid FIDO2 request.");
        }
        return false;
    }

    const auto rpIdW = rpId.toStdWString();
    const auto json = clientData("webauthn.get", rpId);
    auto saltCopy = salt;

    WEBAUTHN_CLIENT_DATA cd = {WEBAUTHN_CLIENT_DATA_CURRENT_VERSION,
                               static_cast<DWORD>(json.size()),
                               reinterpret_cast<PBYTE>(const_cast<char*>(json.constData())),
                               WEBAUTHN_HASH_ALGORITHM_SHA_256};
    WEBAUTHN_CREDENTIAL cred = {WEBAUTHN_CREDENTIAL_CURRENT_VERSION,
                                static_cast<DWORD>(credentialId.size()),
                                reinterpret_cast<PBYTE>(const_cast<char*>(credentialId.constData())),
                                WEBAUTHN_CREDENTIAL_TYPE_PUBLIC_KEY};

    WEBAUTHN_HMAC_SECRET_SALT hs;
    ZeroMemory(&hs, sizeof(hs));
    hs.cbFirst = static_cast<DWORD>(saltCopy.size());
    hs.pbFirst = reinterpret_cast<PBYTE>(saltCopy.data());
    WEBAUTHN_HMAC_SECRET_SALT_VALUES values;
    ZeroMemory(&values, sizeof(values));
    values.pGlobalHmacSalt = &hs;

    WEBAUTHN_AUTHENTICATOR_GET_ASSERTION_OPTIONS options;
    ZeroMemory(&options, sizeof(options));
    options.dwVersion = WEBAUTHN_AUTHENTICATOR_GET_ASSERTION_OPTIONS_CURRENT_VERSION;
    options.dwTimeoutMilliseconds = TimeoutMs;
    options.CredentialList.cCredentials = 1;
    options.CredentialList.pCredentials = &cred;
    options.dwAuthenticatorAttachment = WEBAUTHN_AUTHENTICATOR_ATTACHMENT_CROSS_PLATFORM;
    options.dwUserVerificationRequirement =
        m_requireUv ? WEBAUTHN_USER_VERIFICATION_REQUIRED : WEBAUTHN_USER_VERIFICATION_ANY;
    options.dwFlags = WEBAUTHN_AUTHENTICATOR_HMAC_SECRET_VALUES_FLAG; // use the salt as-is (no PRF transformation)
    options.pHmacSecretSaltValues = &values;

    PWEBAUTHN_ASSERTION assertion = nullptr;
    const HRESULT hr = api().getAssertion(owner(m_parent), rpIdW.c_str(), &cd, &options, &assertion);
    if (FAILED(hr) || !assertion) {
        if (error) {
            *error = describe(FAILED(hr) ? hr : E_FAIL);
        }
        return false;
    }

    bool ok = false;
    if (assertion->pHmacSecret && assertion->pHmacSecret->pbFirst
        && assertion->pHmacSecret->cbFirst == WEBAUTHN_CTAP_ONE_HMAC_SECRET_LENGTH) {
        secret = QByteArray(reinterpret_cast<const char*>(assertion->pHmacSecret->pbFirst),
                            static_cast<int>(assertion->pHmacSecret->cbFirst));
        SecureZeroMemory(assertion->pHmacSecret->pbFirst, assertion->pHmacSecret->cbFirst);
        ok = true;
    } else if (error) {
        *error = tr("The FIDO2 key does not support the hmac-secret extension.");
    }
    api().freeAssertion(assertion);
    SecureZeroMemory(saltCopy.data(), saltCopy.size());
    return ok;
}

#endif // Q_OS_WIN
