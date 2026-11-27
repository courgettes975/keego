# Chemins relatifs en mode portable (correctif du défaut « lettre de lecteur »)

Branche : `feature/02-portable-relative-paths`. Statut : **testé automatiquement et manuellement** (une clé USB, lettre simulée).

## Problème
En mode portable, `LastDatabases`, `LastActiveDatabase`, `LastOpenedDatabases`, `LastKeyFiles` et `LastChallengeResponse`
(`keepassxc_local.ini`) contenaient des chemins absolus (`E:\KEEGO-Portable\data\x.kdbx`). Si la clé reçoit une autre lettre,
l'ouverture automatique échoue (« Échec d'ouverture de E:\… ») et les bases récentes pointent dans le vide.

## Solution (`src/core/Config.cpp`, `Config.h`)
- Tous les accès passent par `Config::get` / `Config::set` : la conversion y est centralisée, aucun appelant n'est modifié.
- **Écriture** (mode portable seulement, `.portable` présent) : un chemin absolu situé sur le même volume que l'application est
  stocké relatif au dossier de l'application (`data\x.kdbx`, ou `..\autre\x.kdbx`).
- **Lecture** : un chemin relatif est résolu par rapport au dossier de l'application. Un chemin absolu (ancien format ou autre
  lecteur) est renvoyé tel quel : compatibilité ascendante.
- Laissés intacts : valeurs vides, URL (`://`, bases distantes), ressources Qt (`:`), chemin sur un autre volume (aucune forme relative).
- `LastKeyFiles` : clés et valeurs converties (chemins). `LastChallengeResponse` : clés seulement (les valeurs sont un descripteur `slot:serial`).
- Hors mode portable : comportement strictement inchangé (chemins absolus).
- Fonctions exposées pour les tests : `Config::toPortablePath`, `Config::fromPortablePath`.

## Tests
`tests/TestConfig.cpp` : 4 nouveaux cas (écrits avant le code ; échec de compilation constaté, puis succès).
- `testPortablePathConversion`, `testPortablePathRoundTrip` : conversions pures, cas limites, autre lecteur (Windows), déplacement du dossier de base.
- `testPortableConfigStoresRelativePaths` : fichier réellement écrit sans chemin absolu, relecture en absolu, hash de clés, descripteur matériel intact.
- `testNonPortableConfigKeepsAbsolutePaths` : régression hors mode portable.
- Vérification de la validité des tests : mutation (écriture non convertie) -> `testPortableConfigStoresRelativePaths` échoue comme attendu, puis code restauré.
- Suite complète : 43/43 hors `testcli` ; `testcli` 3/3 cette fois (intermittence connue, voir `baseline-tests.md`).

## Vérification manuelle (clé SanDisk, `E:`)
1. Base créée par `keego-cli`, ouverte et déverrouillée dans KEEGO depuis la clé : `keepassxc_local.ini` contient `LastDatabases=data\\test-usb.kdbx` (relatif).
2. Copie du paquet sous une autre « lettre » (`subst X:`), copie `E:` de la base renommée pour exclure tout repli : KEEGO démarre,
   résout `X:\data\test-usb.kdbx` et propose le déverrouillage (avant correctif : « Échec d'ouverture de E:\… »).
3. Données de test supprimées de la clé après coup.

## Limites
- Seuls les 5 réglages ci-dessus sont convertis. D'autres chemins mémorisés (dossiers d'import/export/pièces jointes, KeeShare, fichiers récents de Config exportée) restent absolus.
- Un fichier de config écrit en mode portable puis lu par un KeePassXC non portable verrait des chemins relatifs (résolus par rapport à son propre répertoire courant) : ne pas mélanger les configs.
- Le changement de lettre est simulé (`subst`) ; pas de test avec un vrai changement de lettre Windows, ni sous NTFS/FAT32, ni sous Linux/macOS (la fonction est portable mais non exécutée là).
- Bases déplacées vers un autre dossier de la clé sans passer par KEEGO : le chemin relatif devient invalide, comme avant.
