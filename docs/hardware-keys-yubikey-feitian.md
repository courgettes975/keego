# Connexion par clé matérielle : YubiKey (existant) et Feitian (FIDO2, à construire)

Statut : **noyau FIDO2 implémenté et testé (automatique + vraie clé Feitian) ; interface utilisateur non câblée ; YubiKey existante non testée en réel.**

## 1. Ce qui existe déjà (amont, vérifié dans le code)
- **YubiKey / OnlyKey en défi-réponse HMAC-SHA1** (slots 1 et 2), par USB (`src/keys/drivers/YubiKeyInterfaceUSB.cpp`, `ykcore`) et par NFC/lecteur de cartes (`YubiKeyInterfacePCSC.cpp`). Le support est compilé dans KEEGO (la bibliothèque `ykcore.lib` est liée et le bouton « Actualiser les clés matérielles » apparaît à l'écran de déverrouillage).
- **Principe** (`ChallengeResponseKey`, `CompositeKey::challenge`) : le défi est la graine de transformation de la base (KDBX4) ; la réponse de la clé est ajoutée au matériel de clé. Elle s'ajoute au mot de passe et/ou au fichier clé, elle ne les remplace pas.
- **Où l'activer** : « Base de données > Sécurité de la base de données > Ajouter une clé matérielle » (widget `YubiKeyEditWidget`), puis choix de la clé à l'ouverture.
- **Non vérifié ici** : aucune YubiKey branchée, donc ni détection, ni création, ni déverrouillage n'ont été exécutés. Le seul périphérique « Feitian » vu par Windows est `Feitian BLE Reader` (pilote de lecteur de cartes virtuel, sans clé).

## 2. Feitian : pourquoi un composant nouveau
Les clés Feitian ePass FIDO2 parlent FIDO2/CTAP2 ; elles n'offrent généralement pas le défi-réponse HMAC-SHA1 de Yubico. Le seul mécanisme commun et normalisé pour dériver un secret est l'extension **hmac-secret** de CTAP2. Elle fonctionne aussi avec les YubiKey récentes.
À confirmer sur le modèle exact : présence de `hmac-secret` dans les extensions annoncées par la clé (blocage si absente).

## 3. Conception retenue : « KEEGO FIDO2 key » (facultatif, KDBX4 uniquement)
**Ce que c'est** : un composant de clé de plus, à côté du mot de passe et du fichier clé. Le mot de passe maître reste obligatoire. Aucune porte dérobée, aucun mot de passe de secours.

**Principe (corrigé après la première version de ce document)** : un secret `hmac-secret` est propre à *un* credential ; deux clés Feitian donnent donc deux secrets différents. Pour permettre une clé principale **et** une clé de secours, la base reçoit un composant aléatoire `K` de 32 octets, ajouté à la clé composite, et `K` est « enveloppé » séparément pour chaque clé enrôlée :
1. `secret_i = hmac-secret(credentialId_i, salt_i)` (calculé dans la clé ; sel de 32 octets aléatoire par credential, transmis tel quel grâce à l'option « valeurs brutes » de l'API WebAuthn).
2. `wrapKey_i = HKDF-SHA256(secret_i, salt_i, "KEEGO-FIDO2-v1 wrap" || 0x00 || credentialId_i)`.
3. `wrapped_i = nonce(12) || AES-256-GCM(wrapKey_i, nonce, K) || tag(16)` = 60 octets.
N'importe quelle clé enrôlée retrouve le même `K`. `K` n'est jamais stocké en clair ; il est effacé de la mémoire après usage (conteneurs sécurisés).

**Stockage** (métadonnée compatible et ignorable, ordre de préférence du cahier des charges)
- Dans les **données personnalisées publiques KDBX4** (`Database::publicCustomData()`), clé `KEEGO_FIDO2`, JSON versionné compact :
  `{"version":1,"rpId":"keego.local","credentials":[{"id":"<b64>","label":"Feitian bureau","salt":"<b64>","wrapped":"<b64>"}]}`.
- Lisible **avant** déverrouillage : l'écran de déverrouillage de KeePassXC lit déjà l'en-tête public avec une clé nulle (`Database::open(chemin, nullptr)`), ce qui donne les identifiants de credential.
- Ce n'est pas un secret : sans la clé, ni l'identifiant ni le blob ne permettent de dériver quoi que ce soit.
- Lecteur strict : version inconnue ou supérieure, base64 invalide, tailles incorrectes (id 16 à 1024 octets, sel 32, blob 60), liste vide → refus avec message ; champs inconnus d'une version 1.x ultérieure ignorés.

**Compatibilité** (principes 1.3 du cahier des charges)
- Base sans `KEEGO_FIDO2` : strictement inchangée.
- Base avec `KEEGO_FIDO2` : **non ouvrable dans KeePassXC standard** (la clé composite diffère) ; l'entrée publique est ignorée sans corruption. Avertissement explicite à l'activation (à câbler dans l'interface).
- Désactivable : changer la clé sans FIDO2 ré-chiffre la base.
- Accès rapide (Windows Hello / quick unlock) : **à désactiver** pour une base FIDO2, sinon il contournerait la clé matérielle.

## 4. Choix techniques et faisabilité (vérifiés)
- **Windows : API WebAuthn native (`webauthn.dll`), sans droits administrateur, sans dépendance nouvelle.** Version d'API 9 sur ce poste ; `hmac-secret` à la création (extension BOOL) et à l'assertion via `pHmacSecretSaltValues` avec l'option `WEBAUTHN_AUTHENTICATOR_HMAC_SECRET_VALUES_FLAG` (sels bruts, sans transformation PRF). Windows affiche sa propre fenêtre PIN / empreinte / toucher. La session de test n'était pas élevée.
- **Pas de libfido2 ni OpenSSL pour Windows** (contrairement à la première version du plan). Linux/macOS : un backend `libfido2` (BSD-2, vcpkg) reste possible plus tard derrière la même interface `Fido2Backend`.
- **Réseau/télémétrie** : aucune. Les signatures d'attestation et d'assertion ne sont pas vérifiées (seul le `hmac-secret` compte) ; un faux périphérique ne peut rien tirer sans le bon secret.
- Source : notes de version de libfido2 et description de CTAP2 hmac-secret (liens en fin de document) pour le contexte ; la faisabilité Windows est établie par l'essai réel du § 8.

## 5. Modèle de menace (extrait)
| Menace | Réponse |
|---|---|
| Fichier `.kdbx` volé | Mot de passe + clé nécessaires ; credential ID inutile seul |
| Logiciel malveillant local | Toucher à chaque ouverture, verrouillage auto, pas de réponse journalisée, mémoire effacée ; ne protège pas d'un hôte déjà compromis pendant l'utilisation |
| Clé perdue | Clé de secours enrôlée à l'avance ; sinon base perdue (documenté) |
| Faux périphérique HID | Credential lié au RP ID et à la clé ; échec d'assertion = refus, jamais de repli sans la clé |
| Régression KDBX | Tests d'aller-retour sur bases standard avant/après |

## 6. Plan de tests
- **Automatique** : interface `IFido2Backend` avec une fausse clé (déterminisme de la dérivation, mauvaise clé, clé absente, annulation, JSON public versionné et corrompu, base sans extension inchangée octet pour octet, KDBX3 refusé).
- **Manuel avec une vraie clé** : enrôlement, ouverture, mauvais PIN, clé retirée, clé de secours, retrait du FIDO2, ouverture dans KeePassXC standard (doit échouer proprement), clé non compatible `hmac-secret`.

## 7. État d'avancement et preuves
**Matériel détecté** : clé USB composite Feitian (VID 096E, PID 086E : interfaces FIDO HID, lecteur CCID et « FEITIAN Biometrics » ; description « FIDO CCID WBF »), probablement une clé à empreinte ; modèle exact non identifié.

**Fait (branche `feature/04-fido2-key`)**
- `src/keys/fido2/Fido2Backend.h` : interface minimale (créer un credential, obtenir un hmac-secret).
- `src/keys/fido2/Fido2Keyring.{h,cpp}` : HKDF-SHA256, enveloppe AES-256-GCM, JSON public versionné, enrôlement (première clé, clé de secours), déverrouillage, retrait, `Fido2ComponentKey`.
- `src/keys/fido2/Fido2WindowsBackend.{h,cpp}` : backend WebAuthn Windows (`webauthn.lib`).
- `utils/keego/fido2-probe/` : sonde C autonome qui a validé la faisabilité sur la vraie clé.
- Tests : `tests/TestFido2.cpp` (29 cas, écrits avant le code ; vecteur officiel RFC 5869 ; mutation vérifiée : ignorer l'identifiant de credential fait échouer 4 tests) et `tests/TestFido2Hardware.cpp` (manuel, ignoré sans `KEEGO_FIDO2_HARDWARE=1`).

**Preuves sur la vraie clé (poste Windows non administrateur, API WebAuthn 9)**
1. Sonde : même sel → même secret ; sel différent → secret différent ; secret non nul (3 assertions).
2. Test matériel de bout en bout : création du credential, enveloppe de `K`, enregistrement d'une base KDBX4 avec `KEEGO_FIDO2` dans l'en-tête public, relecture de l'en-tête sans clé, déverrouillage par la clé, ouverture de la base avec mot de passe + composant FIDO2 : **réussi** (3 sollicitations de la clé, 18 s).

**Pas encore fait**
- Interface : enrôlement dans « Sécurité de la base de données », choix de la clé à l'ouverture, avertissement de compatibilité, désactivation de l'accès rapide. Rien n'est utilisable depuis les menus.
- Une seule clé testée ; la clé de secours (2e clé) n'a été testée qu'avec une fausse clé.
- Plusieurs credentials sur une seule demande Windows (aujourd'hui une sollicitation par credential essayé).
- YubiKey (existant) : non testée faute de clé.
- Linux/macOS : aucun backend.
- Audit de sécurité indépendant : aucun ; le schéma d'enveloppe est classique (HKDF + AES-GCM) mais non relu par un tiers.

## 8. Pour continuer
1. Votre accord pour câbler l'interface (réglages de clé de la base et écran de déverrouillage), avec les garde-fous ci-dessus.
2. Idéalement une **seconde clé** (Feitian ou YubiKey) pour tester la clé de secours en réel.

Sources consultées : notes de version libfido2 (https://developers.yubico.com/libfido2/Release_Notes.html), description technique de CTAP2 hmac-secret (https://developers.yubico.com/WebAuthn/Concepts/PRF_Extension/CTAP2_HMAC_Secret_Deep_Dive.html).
