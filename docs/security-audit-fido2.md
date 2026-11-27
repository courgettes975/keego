# Audit de sécurité : clé FIDO2 de KEEGO (auto-audit)

Branche : `security/fido2-audit`. Date : 2026-11-27.
**Nature de l'audit : relecture et essais par l'équipe qui a écrit le code. Ce n'est PAS un audit indépendant.** Il ne couvre ni le code amont de KeePassXC, ni Windows, ni le micrologiciel des clés. Une relecture par un tiers reste recommandée avant tout usage sur des secrets réels.

## 1. Périmètre
- `src/keys/fido2/` (enveloppe cryptographique, JSON public, backend Windows), `src/gui/databasekey/Fido2EditWidget.*`, intégrations dans `DatabaseSettingsWidgetDatabaseKey` et `DatabaseOpenWidget`.
- Chaîne de livraison du paquet portable (chargement des DLL, protections du binaire).

## 2. Modèle de menace
| Attaquant | Capacité | Objectif | Résultat |
|---|---|---|---|
| A1 : détient le fichier `.kdbx` seul | lit tout l'en-tête public | ouvrir la base | Doit deviner mot de passe **et** secret `hmac-secret` de 256 bits. Rien de public ne permet de dériver quoi que ce soit (identifiants, sels, blobs chiffrés). |
| A2 : détient le fichier et la clé, sans le mot de passe | peut obtenir `K` (toucher/PIN) | ouvrir la base | `K` est un composant parmi d'autres : le mot de passe reste à forcer. La clé n'apporte pas d'avantage sans lui. |
| A3 : détient le fichier et le mot de passe, pas la clé | | ouvrir la base | Impossible sans la clé (vérifié : « HMAC ne correspond pas »). |
| A4 : fichier modifié par l'attaquant | réécrit l'en-tête public | voler `K` ou tromper l'utilisateur | Il ne peut pas obtenir `K` : ses blobs ne contiennent pas `K`. Au pire : déni de service ou demandes de clé inutiles (bornées, voir F3). Supprimer l'entrée n'ouvre rien. |
| A5 : logiciel malveillant sur le poste de l'utilisateur | exécute du code, observe la mémoire | capturer secrets | **Hors protection** : un poste compromis pendant un déverrouillage obtient `K` et le mot de passe. Mitigations partielles : toucher exigé, effacement mémoire au mieux (F4), verrouillage automatique amont. |
| A6 : écriture sur la clé USB (paquet portable) | remplace des fichiers | exécuter du code | Voir F2 : exposition inhérente au portable ; durcissement partiel. |
| A7 : vol de la clé matérielle seule | | | Sans fichier ni mot de passe : rien. |

## 3. Constats
Gravité : Élevée / Moyenne / Faible / Info. « Corrigé » = correctif et test dans cette branche.

| ID | Gravité | Constat | Statut |
|---|---|---|---|
| F1 | Élevée (perte de données) | Hypothèse : convertir la base en KDBX 3 / AES-KDF supprimerait l'enregistrement public FIDO2 (KDBX 3 n'a pas de données publiques) et rendrait la base irrécupérable. **Vérifié :** `KeePass2Writer::kdbxVersionRequired` impose déjà KDBX 4 dès que les données publiques existent, et re-transforme la clé. | **Pas de défaut.** Test de non-régression `testKdbx3ConversionKeepsFido2Openable`. |
| F2 | Moyenne | `KEEGO.exe` importait `webauthn.dll` statiquement : le chargeur cherche d'abord le dossier de l'application. **Prouvé :** une DLL valide renommée `webauthn.dll` placée à côté de l'exécutable était chargée à la place de celle de Windows. Un fichier déposé sur la clé USB s'exécutait dans KEEGO. | **Corrigé.** Chargement à l'exécution par `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`, plus d'import statique (`dumpbin` : 0 dépendance). Test `testWebauthnIsLoadedFromSystem32` (mutation vérifiée : il échoue si le correctif est retiré). Même classe que l'avis YSA-2026-01 de libfido2. |
| F3 | Faible à moyenne | L'enregistrement public est lu depuis un en-tête non authentifié avant déverrouillage. Une liste de milliers de credentials faisait demander la clé autant de fois ; JSON de taille illimitée. | **Corrigé.** Maximum 16 clés, JSON ≤ 64 Kio, refus à la lecture et à l'enrôlement. Test `testJsonLimits`. |
| F4 | Faible | Des copies de `K`, du secret `hmac-secret` et de la clé d'enveloppe restaient en mémoire (`QByteArray` non effacés, `K` gardé par le widget de réglages tant que la page vivait). | **Atténué, pas éliminé.** Effacement explicite (`Botan::secure_scrub_memory`) du secret, de la clé d'enveloppe, du PRK HKDF et des copies du widget (à la fermeture ou à l'enregistrement). Limite : les temporaires de Qt et de Botan, les copies du système d'exploitation et la mémoire d'échange ne sont pas maîtrisés. |
| F5 | Faible | Enrôlement exécuté dans un fil de travail pendant que l'interface tourne : un second « OK » pouvait ré-entrer dans l'enrôlement. | **Corrigé.** Garde de ré-entrance (`m_busy`). |
| F6 | Info | Ordre des composants : le hachage dépend de l'ordre (mot de passe, fichier clé, FIDO2). Réglages et déverrouillage utilisent le même ordre (vérifié à la lecture du code). | Test `testKeyfileAndFido2ComponentOrder` documente le piège. **Mot de passe + fichier clé + FIDO2 n'a pas été essayé avec une vraie clé.** |
| F7 | Info | Les étiquettes de clés (« Feitian bureau ») et le nombre de clés sont **en clair** dans l'en-tête. Les identifiants de credential sont distincts par base : pas de corrélation entre bases. | Accepté, documenté. Éviter des étiquettes sensibles. |
| F8 | Info | Si la clé matérielle est perdue sans clé de secours, la base est irrécupérable. Un ancien exemplaire du fichier (avant révocation d'une clé) reste ouvrable par l'ancienne clé. | Accepté (aucune porte dérobée par conception). Pour faire tourner `K` : « Retirer FIDO2 » puis réajouter. |
| F9 | Info | Une application locale connaissant l'identifiant de credential peut demander à Windows un `hmac-secret` pour `keego.local` ; la clé exige un geste de l'utilisateur et Windows affiche la demande. Un faux fichier ne peut pas extraire le secret (l'application seule le reçoit). | Limite connue du modèle (A5). |
| F10 | Info | Avec plusieurs clés enrôlées, le déverrouillage essaie les credentials un par un : une demande Windows par credential absent, avec délai pouvant atteindre 90 s. | Ergonomie, pas sécurité. Piste : une seule requête avec liste de credentials. |
| F11 | Info | Les signatures d'attestation et d'assertion ne sont pas vérifiées : un faux périphérique peut renvoyer un `hmac-secret` arbitraire, mais cela provoque un échec d'authentification AES-GCM, jamais une fuite. | Accepté. |

## 4. Cryptographie : revue
- **HKDF-SHA256** (RFC 5869, un bloc) : vecteur officiel 1 vérifié (`testHkdfKnownAnswer`).
- **Dérivation** : `wrapKey = HKDF(secret, sel_credential, "KEEGO-FIDO2-v1 wrap" || 0 || id)` : séparation de domaine par credential, un sel aléatoire de 32 octets par credential.
- **AES-256-GCM** : nonce de 96 bits aléatoire par enveloppe, clé unique par (credential, sel) ; refus sur toute modification d'un octet (testé sur les 60 positions), mauvais secret, mauvais identifiant ou mauvais sel, tailles invalides.
- **Composant `K`** : 32 octets aléatoires du générateur du projet, ajouté à la clé composite comme un fichier clé ; jamais écrit en clair.
- **Non revu par un cryptographe tiers.** Aucun test de canal auxiliaire (temps, cache).

## 5. Chaîne de livraison (portable)
- Binaire `KEEGO.exe` : ASLR (base dynamique, haute entropie), DEP, Control Flow Guard activés (vérifié avec `dumpbin /headers`).
- **Exposition inhérente au portable** : les DLL de Qt et de Botan se trouvent dans le dossier de l'application et sont chargées depuis celui-ci. Quiconque peut écrire sur la clé USB peut les remplacer, comme `KEEGO.exe` lui-même. Seule `webauthn.dll` (DLL système) est durcie. Recommandation : ne pas laisser la clé sans surveillance, vérifier `SHA256SUMS.txt`, signer les binaires (fait ensuite, auto-signé : voir `keego-code-signing.md`).
- Pas de vérification de mise à jour ni de code réseau dans le code FIDO2 ; aucun journal, aucune trace de debug (vérifié par recherche).

## 6. Vérifications effectuées (preuves)
- Suite de tests : 46/46 hors `testcli` (intermittent connu), `testfido2` 33 cas dont les 4 cas d'audit.
- Mutations : (a) ignorer l'identifiant de credential à la lecture : 4 tests échouent ; (b) charger `webauthn.dll` avec l'ordre par défaut : le test d'audit échoue.
- Essai réel après les correctifs : enrôlement, enveloppe, enregistrement KDBX 4, relecture, déverrouillage et ouverture avec la Feitian (`testRealKeyEnrollUnlockAndDatabase`, 3 sollicitations).
- Essais réels antérieurs (interface) : enrôlement, déverrouillage, clé de secours, retrait, création par l'assistant.

## 7. Ce qui n'est pas couvert
- Audit indépendant, test d'intrusion, analyse de la mémoire en cours d'exécution, fuzzing du lecteur KDBX.
- Le reste du code KeePassXC (hérité de l'amont), le thème, le traducteur de marque, les fonctions réseau amont (icônes, HIBP : actives à la demande de l'utilisateur ; vérification de mise à jour : retirée).
- Linux/macOS (aucun backend FIDO2), YubiKey (défi-réponse existant), plusieurs clés physiques différentes, combinaison avec une clé YubiKey ou un accès rapide.
- Signature de code, reproductibilité du build, chaîne d'approvisionnement des dépendances (vcpkg épinglé par `builtin-baseline`).

## 8. Recommandations
1. Faire relire le schéma (section 4) et le lecteur du JSON public par un tiers avant usage sur des données réelles.
2. Enrôler systématiquement une clé de secours stockée séparément ; tester l'ouverture avec chacune.
3. Signer les exécutables et publier les empreintes ; envisager un installateur dans un dossier protégé pour les postes partagés.
4. Remplacer le déverrouillage par credential unique par une requête groupée (F10).
5. Ajouter un fuzzer sur `Fido2KeyData::fromJson` et sur la lecture de l'en-tête KDBX 4 avec des données publiques volumineuses.
