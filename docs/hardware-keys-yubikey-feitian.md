# Connexion par clé matérielle : YubiKey (existant) et Feitian (FIDO2, à construire)

Statut : **FIDO2 (Feitian) implémenté, câblé dans l'interface et validé sur une vraie clé : enrôlement, déverrouillage, clé de secours, retrait et création par l'assistant « Nouvelle base de données » ; YubiKey existante non testée en réel.**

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
**Matériel** : clé USB composite Feitian (VID 096E, PID 086E : interfaces FIDO HID, lecteur CCID et « FEITIAN Biometrics » ; description « FIDO CCID WBF »), probablement une clé à empreinte ; modèle exact non identifié.

**Utilisation (Windows)**
1. Ouvrir la base, puis « Base de données > Sécurité de la base de données > Ajouter une protection supplémentaire ».
2. Section « Clé de sécurité FIDO2 » : « Ajouter une clé FIDO2 », nommer la clé, OK. Windows demande **deux fois** la clé (création, puis protection du composant). La base est enregistrée automatiquement avec la nouvelle clé (comportement amont lors d'un changement de clé).
3. Ensuite, « Clé de secours… » ajoute une seconde clé (fortement recommandé) ; « Retirer FIDO2 » supprime la protection et ré-chiffre la base.
4. À l'ouverture, l'écran de déverrouillage affiche un message FIDO2 ; mot de passe + clé (Windows demande la clé une fois). L'accès rapide (Windows Hello) est désactivé pour ces bases.

**Fait**
- Noyau (`src/keys/fido2/`) : interface `Fido2Backend`, `Fido2Keyring` (HKDF-SHA256, AES-256-GCM, JSON public versionné, clé principale et de secours), `Fido2WindowsBackend` (API WebAuthn).
- Interface : `Fido2EditWidget` (réglages de clé de la base), `DatabaseSettingsWidgetDatabaseKey` (enrôlement, retrait, enregistrement/suppression de l'entrée publique), `DatabaseOpenWidget` (détection avant déverrouillage, demande de la clé, pas d'accès rapide), traductions françaises.
- Tests : `tests/TestFido2.cpp` (29 cas, écrits avant le code ; vecteur RFC 5869 ; mutation vérifiée), `tests/TestFido2Hardware.cpp` (manuel, `KEEGO_FIDO2_HARDWARE=1`). Suite complète : 46/46 hors `testcli`.

**Preuves sur la vraie clé (poste non administrateur, API WebAuthn 9)**
1. Sonde C autonome : même sel, même secret ; sel différent, secret différent.
2. Test matériel du noyau : création, enveloppe, base KDBX4 avec `KEEGO_FIDO2` dans l'en-tête public, relecture sans clé, déverrouillage, ouverture : réussi.
6. **Assistant « Nouvelle base de données »** : même widget à la page « Identifiants » ; création d'une base avec mot de passe + clé FIDO2 (deux sollicitations de la clé au clic sur « Done », enregistrement ensuite), en-tête public avec une clé enrôlée, `keepassxc-cli` refuse le mot de passe seul (« HMAC ne correspond pas »), puis réouverture par l'interface avec message FIDO2 et clé : base déverrouillée. Un mot de passe jugé faible affiche d'abord l'avertissement habituel (« Poursuivre avec un mot de passe faible ») avant l'enrôlement.
4. **Clé de secours** (interface, 2e credential) : la base passe de 1 à 2 clés enrôlées ; test matériel `testRealKeyEachCredentialAloneOpensDatabase` : chaque credential, pris seul (l'autre retiré en mémoire), déverrouille et ouvre la vraie base (2 sollicitations).
5. **Retrait** (interface, « Retirer FIDO2 » puis OK, une sollicitation pour déverrouiller) : l'entrée `KEEGO_FIDO2` disparaît de l'en-tête et `keepassxc-cli` ouvre alors la base avec le seul mot de passe, entrée intacte.
3. **Par l'interface** : enrôlement depuis « Sécurité de la base de données » (la base enregistrée refuse alors le mot de passe seul : « HMAC ne correspond pas », et son en-tête public contient l'entrée `KEEGO_FIDO2`) ; puis réouverture : message FIDO2 affiché, mot de passe saisi, clé demandée par Windows, base déverrouillée.

**Remarque d'essai** : lancé sans fenêtre visible, le test matériel a attendu 300 s sans que la demande Windows ne soit vue ; lancé normalement, il passe en 60 s. Dans l'application, la fenêtre principale sert de parent à la demande.

**Défauts trouvés et corrigés pendant les essais**
- Une description FIDO2 trop longue élargissait toute la page de réglages (défilement horizontal) : texte raccourci, libellés de boutons raccourcis.
- Le traducteur de marque réécrivait « KeePassXC standard » en « KEEGO standard » dans l'avertissement de compatibilité : phrase reformulée (« clients KeePass standard »).

**Limites et points ouverts**
- Une seule clé physique disponible : la « clé de secours » des essais est un 2e credential créé sur la même clé. Le mécanisme (deux enveloppes, un même composant) est validé ; deux clés physiques différentes n'ont jamais été testées ensemble.
- La ligne de commande (`keepassxc-cli`, option `--pw-stdin` de l'application) ne sait pas ouvrir une base FIDO2 : le mot de passe seul échoue. Pas de prise en charge prévue dans cette phase.
- Une demande Windows par credential essayé (si deux clés sont enrôlées et que la première est absente, la demande pour la première échoue avant d'essayer la seconde).
- Windows uniquement (API WebAuthn) ; Linux/macOS : aucun backend.
- YubiKey (défi-réponse HMAC-SHA1 existant) : non testée en réel, aucune YubiKey disponible.
- Aucun audit de sécurité indépendant. Les signatures d'attestation/assertion ne sont pas vérifiées (seul `hmac-secret` est utilisé).
- Si la clé est perdue sans clé de secours, la base est irrécupérable (par conception, aucune porte dérobée).

## 7 bis. Mode « clé seule » (la clé remplace le mot de passe, le mot de passe sert de secours)

**Statut : code écrit, compilé, testé par des tests unitaires (clé simulée). Pas encore essayé avec la vraie clé Feitian ni par l'interface (l'essai d'interface automatisé a été bloqué par le défaut connu du déverrouillage, voir `docs/keego-manual-checks.md`).**

Usage : Base de données > Sécurité de la base de données. La section « Clé de sécurité FIDO2 » est visible directement (plus cachée sous « Ajouter une protection supplémentaire »), avec :
- **« Utiliser une clé de sécurité »** : enrôle la clé (Feitian K49, YubiKey 5 : toute clé FIDO2 avec l'extension hmac-secret ; la YubiKey n'a pas été essayée) ; **« Clé de secours… »** en ajoute une autre ; **« Désactiver la clé de sécurité »** retire la protection et ré-chiffre la base.
- **Case « Ouvrir la base avec la clé de sécurité seule (sans mot de passe à saisir) »**, cochable à l'enrôlement et réversible plus tard (la décocher ramène au mode mot de passe + clé, un mot de passe est alors demandé). Si un mot de passe est défini dans la même page, il devient le mot de passe de secours. Si aucun n'est défini, KEEGO demande une confirmation explicite : la clé est alors la seule porte (prévoir une clé de secours).

Conception (extension facultative, KDBX4) :
- La clé composite de la base devient **le seul composant FIDO2 K** (plus de composant mot de passe). La clé et son PIN protègent donc seuls la base.
- Pour que le mot de passe serve de secours, K est aussi enveloppé sous le mot de passe : `SHA-256(mot de passe)` → Argon2id (128 Mio, 4 itérations, 2 voies, sel aléatoire de 32 octets) → HKDF-SHA256 (`"KEEGO-FIDO2-v1 password wrap"`) → AES-256-GCM. Le résultat est stocké dans le champ facultatif `passwordWrap` du JSON `KEEGO_FIDO2` (même version de format 1 : un lecteur plus ancien ignore le champ et ouvre alors avec la clé seule).
- Le JSON porte aussi `"keyOnly": true` (clé seule), avec ou sans `passwordWrap` : sans lui, la base n'a **aucun** mot de passe de secours.
- Le JSON porte aussi `"keyOnly": true` (clé seule), avec ou sans `passwordWrap` : sans lui, la base n'a **aucun** mot de passe de secours.
- Le champ est lu **avant** le déverrouillage, depuis un en-tête non authentifié : ses paramètres sont bornés (mémoire 8 Mio à 1 Gio, 1 à 100 itérations, 1 à 16 voies, tailles exactes). Un champ invalide rend tout l'enregistrement inutilisable plutôt que partiellement cru.
- Une clé de secours (« Clé de secours… ») s'ajoute comme avant ; changer le mot de passe de secours : ajouter un mot de passe dans la même page puis OK (il remplace l'enveloppe).
- Refusé avec un fichier-clé ou une YubiKey (la clé composite doit être K seul).

Sécurité à connaître :
- La base n'est plus qu'aussi forte que **le PIN de la clé** (la vérification d'utilisateur est exigée) ou, par la voie de secours, que **le mot de passe de secours** : la voie de secours devient la porte la plus faible. Choisissez un mot de passe long. Le coût Argon2 limite le test massif hors ligne d'un fichier volé, il ne remplace pas un bon mot de passe.
- Une clé sans PIN défini refusera la vérification d'utilisateur exigée : définissez d'abord un PIN sur la clé.
- Perte de la clé : ouvrir par le mot de passe de secours, puis enrôler une autre clé. Perte de la clé **et** oubli du mot de passe : base irrécupérable (aucune porte dérobée).

Vérifié (tests unitaires `testfido2`, 50 cas dont 18 nouveaux) : aller-retour de l'enveloppe, mauvais mot de passe, modification de chaque octet et de chaque paramètre, JSON (aller-retour, compatibilité avec un enregistrement sans le champ, 13 jeux de paramètres hostiles refusés), base enregistrée avec K seul ouvrable par la clé simulée **et** par le mot de passe de secours (sans solliciter la clé), non ouvrable par le seul mot de passe comme composant, ni par une autre clé.

Non vérifié : essai avec la vraie clé Feitian ; écrans (case à cocher, messages) en réel ; ouverture en pratique avec PIN ; retour du mode « clé seule » au mode « mot de passe + clé » (non prévu : retirer FIDO2 puis le rajouter) ; durée réelle d'Argon2 sur d'autres machines.

## 8. Pour continuer
1. Idéalement une **seconde clé physique** (Feitian ou YubiKey) pour tester deux clés différentes ensemble et la YubiKey existante.
2. Choisir la suite : audit de sécurité du schéma, backend Linux/macOS, ou prise en charge de la ligne de commande.

Sources consultées : notes de version libfido2 (https://developers.yubico.com/libfido2/Release_Notes.html), description technique de CTAP2 hmac-secret (https://developers.yubico.com/WebAuthn/Concepts/PRF_Extension/CTAP2_HMAC_Secret_Deep_Dive.html).
