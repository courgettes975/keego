/* KEEGO - sonde FIDO2 hmac-secret via l'API WebAuthn de Windows (sans droits administrateur).
 * Usage de test uniquement : cree un credential jetable (non resident) pour le RP "keego.local",
 * puis demande 3 assertions hmac-secret (sel A, sel A, sel B) et compare les resultats EN MEMOIRE.
 * Aucun secret n'est affiche ni ecrit : seulement des booleens et des longueurs.
 */
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <webauthn.h>

static void rnd(BYTE *p, ULONG n) { BCryptGenRandom(NULL, p, n, BCRYPT_USE_SYSTEM_PREFERRED_RNG); }

static const char *client_json_create =
    "{\"type\":\"webauthn.create\",\"challenge\":\"a2VlZ28tcHJvYmUtY2hhbGxlbmdl\",\"origin\":\"https://keego.local\"}";
static const char *client_json_get =
    "{\"type\":\"webauthn.get\",\"challenge\":\"a2VlZ28tcHJvYmUtY2hhbGxlbmdl\",\"origin\":\"https://keego.local\"}";

static HRESULT get_secret(HWND hwnd, const BYTE *credId, DWORD credIdLen, BYTE salt[32], BYTE out[32], const char *label)
{
    WEBAUTHN_CLIENT_DATA cd = {WEBAUTHN_CLIENT_DATA_CURRENT_VERSION, (DWORD)strlen(client_json_get),
                               (PBYTE)client_json_get, WEBAUTHN_HASH_ALGORITHM_SHA_256};
    WEBAUTHN_CREDENTIAL cred = {WEBAUTHN_CREDENTIAL_CURRENT_VERSION, credIdLen, (PBYTE)credId,
                                WEBAUTHN_CREDENTIAL_TYPE_PUBLIC_KEY};
    WEBAUTHN_HMAC_SECRET_SALT hs;
    WEBAUTHN_HMAC_SECRET_SALT_VALUES hv;
    WEBAUTHN_AUTHENTICATOR_GET_ASSERTION_OPTIONS opt;
    PWEBAUTHN_ASSERTION as = NULL;
    HRESULT hr;

    memset(&hs, 0, sizeof hs);
    hs.cbFirst = 32;
    hs.pbFirst = salt;
    memset(&hv, 0, sizeof hv);
    hv.pGlobalHmacSalt = &hs;
    memset(&opt, 0, sizeof opt);
    opt.dwVersion = WEBAUTHN_AUTHENTICATOR_GET_ASSERTION_OPTIONS_CURRENT_VERSION;
    opt.dwTimeoutMilliseconds = 90000;
    opt.CredentialList.cCredentials = 1;
    opt.CredentialList.pCredentials = &cred;
    opt.dwAuthenticatorAttachment = WEBAUTHN_AUTHENTICATOR_ATTACHMENT_CROSS_PLATFORM;
    opt.dwUserVerificationRequirement = WEBAUTHN_USER_VERIFICATION_REQUIRED;
    opt.dwFlags = WEBAUTHN_AUTHENTICATOR_HMAC_SECRET_VALUES_FLAG; /* sel utilise tel quel (pas de transformation PRF) */
    opt.pHmacSecretSaltValues = &hv;

    printf("[%s] demande d'assertion hmac-secret... (suivez la fenetre Windows)\n", label);
    fflush(stdout);
    hr = WebAuthNAuthenticatorGetAssertion(hwnd, L"keego.local", &cd, &opt, &as);
    if (FAILED(hr) || !as) {
        printf("[%s] ECHEC hr=0x%08lX (%ls)\n", label, (unsigned long)hr, WebAuthNGetErrorName(hr));
        return hr ? hr : E_FAIL;
    }
    if (!as->pHmacSecret || as->pHmacSecret->cbFirst != 32 || !as->pHmacSecret->pbFirst) {
        printf("[%s] assertion OK mais AUCUN hmac-secret renvoye (pHmacSecret=%p)\n", label, (void *)as->pHmacSecret);
        WebAuthNFreeAssertion(as);
        return E_NOTIMPL;
    }
    memcpy(out, as->pHmacSecret->pbFirst, 32);
    printf("[%s] OK : hmac-secret de 32 octets recu\n", label);
    SecureZeroMemory(as->pHmacSecret->pbFirst, 32);
    WebAuthNFreeAssertion(as);
    return S_OK;
}

int main(void)
{
    printf("Version API WebAuthn : %lu\n", (unsigned long)WebAuthNGetApiVersionNumber());
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"KEEGO - test cle FIDO2 (suivez la fenetre de securite Windows)",
                                WS_POPUP | WS_CAPTION | WS_VISIBLE, 200, 200, 520, 60, NULL, NULL, NULL, NULL);
    if (!hwnd)
        hwnd = GetForegroundWindow();

    /* 1) creation d'un credential jetable avec l'extension hmac-secret */
    WEBAUTHN_RP_ENTITY_INFORMATION rp = {WEBAUTHN_RP_ENTITY_INFORMATION_CURRENT_VERSION, L"keego.local", L"KEEGO (test)", NULL};
    BYTE uid[16];
    rnd(uid, sizeof uid);
    WEBAUTHN_USER_ENTITY_INFORMATION user = {WEBAUTHN_USER_ENTITY_INFORMATION_CURRENT_VERSION, sizeof uid, uid,
                                             L"keego-test", NULL, L"KEEGO test"};
    WEBAUTHN_COSE_CREDENTIAL_PARAMETER cp = {WEBAUTHN_COSE_CREDENTIAL_PARAMETER_CURRENT_VERSION,
                                             WEBAUTHN_CREDENTIAL_TYPE_PUBLIC_KEY, WEBAUTHN_COSE_ALGORITHM_ECDSA_P256_WITH_SHA256};
    WEBAUTHN_COSE_CREDENTIAL_PARAMETERS cps = {1, &cp};
    WEBAUTHN_CLIENT_DATA cd = {WEBAUTHN_CLIENT_DATA_CURRENT_VERSION, (DWORD)strlen(client_json_create),
                               (PBYTE)client_json_create, WEBAUTHN_HASH_ALGORITHM_SHA_256};
    BOOL yes = TRUE;
    WEBAUTHN_EXTENSION ext = {WEBAUTHN_EXTENSIONS_IDENTIFIER_HMAC_SECRET, sizeof yes, &yes};
    WEBAUTHN_AUTHENTICATOR_MAKE_CREDENTIAL_OPTIONS mo;
    PWEBAUTHN_CREDENTIAL_ATTESTATION att = NULL;
    memset(&mo, 0, sizeof mo);
    mo.dwVersion = WEBAUTHN_AUTHENTICATOR_MAKE_CREDENTIAL_OPTIONS_CURRENT_VERSION;
    mo.dwTimeoutMilliseconds = 90000;
    mo.Extensions.cExtensions = 1;
    mo.Extensions.pExtensions = &ext;
    mo.dwAuthenticatorAttachment = WEBAUTHN_AUTHENTICATOR_ATTACHMENT_CROSS_PLATFORM;
    mo.bRequireResidentKey = FALSE;
    mo.dwUserVerificationRequirement = WEBAUTHN_USER_VERIFICATION_REQUIRED;
    mo.dwAttestationConveyancePreference = WEBAUTHN_ATTESTATION_CONVEYANCE_PREFERENCE_NONE;

    printf("[creation] creation d'un credential jetable... (suivez la fenetre Windows)\n");
    fflush(stdout);
    HRESULT hr = WebAuthNAuthenticatorMakeCredential(hwnd, &rp, &user, &cps, &cd, &mo, &att);
    if (FAILED(hr) || !att) {
        printf("[creation] ECHEC hr=0x%08lX (%ls)\n", (unsigned long)hr, WebAuthNGetErrorName(hr));
        return 2;
    }
    printf("[creation] OK : credential de %lu octets (non resident)\n", (unsigned long)att->cbCredentialId);
    BYTE credId[1024];
    DWORD credIdLen = att->cbCredentialId;
    if (credIdLen > sizeof credId) {
        printf("identifiant trop long\n");
        return 3;
    }
    memcpy(credId, att->pbCredentialId, credIdLen);
    WebAuthNFreeCredentialAttestation(att);

    /* 2) trois assertions : sel A, sel A, sel B */
    BYTE saltA[32], saltB[32], r1[32], r2[32], r3[32];
    rnd(saltA, 32);
    rnd(saltB, 32);
    if (FAILED(get_secret(hwnd, credId, credIdLen, saltA, r1, "A#1"))) return 4;
    if (FAILED(get_secret(hwnd, credId, credIdLen, saltA, r2, "A#2"))) return 5;
    if (FAILED(get_secret(hwnd, credId, credIdLen, saltB, r3, "B#1"))) return 6;

    int same = memcmp(r1, r2, 32) == 0;
    int diff = memcmp(r1, r3, 32) != 0;
    int notzero = 0;
    for (int i = 0; i < 32; i++) notzero |= r1[i];
    printf("\nRESULTAT : meme sel => meme secret : %s | sel different => secret different : %s | secret non nul : %s\n",
           same ? "OUI" : "NON", diff ? "OUI" : "NON", notzero ? "OUI" : "NON");
    SecureZeroMemory(r1, 32); SecureZeroMemory(r2, 32); SecureZeroMemory(r3, 32);
    return (same && diff && notzero) ? 0 : 7;
}
