# Connexion par clé matérielle : YubiKey (existant) et Feitian (FIDO2, à construire)

Statut : **spécifié, non implémenté pour Feitian ; YubiKey non testée en réel**. Aucune clé de sécurité n'était branchée lors de l'audit.

## 1. Ce qui existe déjà (amont, vérifié dans le code)
- **YubiKey / OnlyKey en défi-réponse HMAC-SHA1** (slots 1 et 2), par USB (`src/keys/drivers/YubiKeyInterfaceUSB.cpp`, `ykcore`) et par NFC/lecteur de cartes (`YubiKeyInterfacePCSC.cpp`). Le support est compilé dans KEEGO (la bibliothèque `ykcore.lib` est liée et le bouton « Actualiser les clés matérielles » apparaît à l'écran de déverrouillage).
- **Principe** (`ChallengeResponseKey`, `CompositeKey::challenge`) : le défi est la graine de transformation de la base (KDBX4) ; la réponse de la clé est ajoutée au matériel de clé. Elle s'ajoute au mot de passe et/ou au fichier clé, elle ne les remplace pas.
- **Où l'activer** : « Base de données > Sécurité de la base de données > Ajouter une clé matérielle » (widget `YubiKeyEditWidget`), puis choix de la clé à l'ouverture.
- **Non vérifié ici** : aucune YubiKey branchée, donc ni détection, ni création, ni déverrouillage n'ont été exécutés. Le seul périphérique « Feitian » vu par Windows est `Feitian BLE Reader` (pilote de lecteur de cartes virtuel, sans clé).

## 2. Feitian : pourquoi un composant nouveau
Les clés Feitian ePass FIDO2 parlent FIDO2/CTAP2 ; elles n'offrent généralement pas le défi-réponse HMAC-SHA1 de Yubico. Le seul mécanisme commun et normalisé pour dériver un secret est l'extension **hmac-secret** de CTAP2. Elle fonctionne aussi avec les YubiKey récentes.
À confirmer sur le modèle exact : présence de `hmac-secret` dans les extensions annoncées par la clé (blocage si absente).

## 3. Conception proposée : « KEEGO FIDO2 key » (facultatif)
**Ce que c'est** : un composant de clé de plus, à côté du mot de passe et du fichier clé. Le mot de passe maître reste obligatoire. Aucune porte dérobée, aucun mot de passe de secours.

**Dérivation**
1. À l'enrôlement : `makeCredential` avec `hmac-secret`, vérification utilisateur (PIN) exigée si la clé la gère, présence (toucher) toujours exigée. L'identifiant de rattachement (RP ID) est fixe : `keego.local`.
2. À chaque ouverture : `getAssertion` avec `hmac-secret` ; sel de 32 octets = `SHA-256("KEEGO-FIDO2-v1" || graine de transformation)`. Même logique de défi que le YubiKey existant.
3. Réponse (32 octets) passée par HKDF avec le contexte `KEEGO-FIDO2-v1` avant d'être ajoutée au matériel de clé. Effacement mémoire avec les conteneurs sécurisés déjà utilisés par `ChallengeResponseKey`.

**Stockage** (ordre de préférence du cahier des charges : métadonnée compatible et ignorable)
- Dans les **données personnalisées publiques KDBX4** (`Database::publicCustomData()`, déjà écrites par `Kdbx4Writer`), clé `KEEGO_FIDO2`, valeur JSON versionnée :
  `{ "version": 1, "rpId": "keego.local", "credentials": [ { "id": "<base64>", "label": "Feitian bureau", "uv": "required" } ] }`.
- L'identifiant de credential n'est pas un secret (sans la clé, il ne permet de dériver rien). Il est en clair car il faut le lire **avant** de déverrouiller.
- **Plusieurs credentials** (clé principale + clé de secours) : fortement recommandé ; sans clé de secours, perdre la clé = perdre la base.

**Compatibilité** (principes 1.3 du cahier des charges)
- Une base sans `KEEGO_FIDO2` : strictement inchangée et ouvrable partout.
- Une base avec `KEEGO_FIDO2` : **non ouvrable dans KeePassXC standard** (le matériel de clé est différent) ; l'entrée publique est ignorée sans corruption par les autres clients. Avertissement explicite à l'activation.
- Désactivable : « Changer la clé » sans FIDO2 ré-chiffre la base ; export possible.
- KDBX4 uniquement (KDBX3 refusé avec message clair).

**Interface**
- Sécurité de la base de données : section « Clé FIDO2 (Feitian, YubiKey…) » : Enrôler, Ajouter une clé de secours, Retirer, avec avertissement de compatibilité.
- Déverrouillage : la liste des clés matérielles propose aussi les clés FIDO2 détectées ; toucher/PIN demandés par la clé ou par Windows.

## 4. Choix techniques et faisabilité (à confirmer pendant l'implémentation)
- **Bibliothèque** : `libfido2` 1.17.0 (BSD-2-Clause), port vcpkg présent ; dépendances `libcbor` (MIT), `openssl`, `zlib`. Impact : build plus long (OpenSSL), 3 DLL de plus dans le paquet, `THIRD_PARTY_NOTICES.md` à compléter.
- **Windows** : l'accès direct HID aux clés FIDO exige en général des droits administrateur (indices concordants, pas confirmé par la documentation officielle lue). Les notes de version de libfido2 1.17.0 indiquent la prise en charge de `hmac-secret` via **`windows://hello`** (API WebAuthn de Windows, sels de 64 octets) : c'est le chemin prévu, car il fonctionne sans élévation et affiche l'interface native PIN/toucher. Les notes de version mentionnent aussi un correctif de sécurité sur le chemin de recherche de `webauthn.dll` (YSA-2026-01) : utiliser la version 1.17.0 ou plus récente.
- **Linux/macOS** : accès HID direct (règles udev sous Linux).
- **Réseau/télémétrie** : aucune.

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

## 7. Ce qu'il me faut pour continuer
1. Le **modèle exact** de la Feitian (ex. ePass FIDO2, K40…) et si elle est USB, NFC ou BLE.
2. La clé **branchée** sur ce PC pour les essais manuels ; si possible une YubiKey pour valider le chemin existant.
3. Votre accord sur : base FIDO2 non ouvrable dans KeePassXC standard (extension facultative) et sur la dépendance OpenSSL.

Sources consultées : notes de version libfido2 (https://developers.yubico.com/libfido2/Release_Notes.html), description technique de CTAP2 hmac-secret (https://developers.yubico.com/WebAuthn/Concepts/PRF_Extension/CTAP2_HMAC_Secret_Deep_Dive.html).
