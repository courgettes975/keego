# Phase 1 : identité KEEGO et paquet portable

Branche : `feature/01-keego-identity`. Base : KeePassXC 2.8.0 (branche `develop`, version affichée « 2.8.0-snapshot »).
Statut : **compilé, testé automatiquement (avec réserve `testcli`), testé manuellement (démarrage, CLI sur une base réelle)**. Non validé : voir « Limites ».

## Modifications du code (minimales, 6 fichiers)
| Fichier | Changement | Raison |
|---|---|---|
| `CMakeLists.txt` | Windows : `PROGNAME = KEEGO` (exécutable `KEEGO.exe`) | ne pas entrer en collision avec KeePassXC |
| `CMakeLists.txt` | `KPXC_FEATURE_UPDATES` : défaut `OFF` | le fork ne doit jamais interroger le canal de mise à jour amont |
| `src/main.cpp` | nom d'application `KEEGO`, id `org.keego.KEEGO` | répertoire de config non portable distinct (`%APPDATA%\KEEGO`) |
| `src/gui/Application.cpp` | identifiant de verrou/socket `keego` | sinon KEEGO passerait la main à une instance KeePassXC déjà ouverte |
| `src/gui/MainWindow.cpp`, `MainWindow.ui` | titre de fenêtre `KEEGO` | identité visible |
| `src/CMakeLists.txt` | `Taskkill /IM KEEGO.exe` (installateur NSIS) | ne pas tuer un KeePassXC lors d'une installation KEEGO |

## Paquet portable
Script : `utils/keego/make-portable.ps1` (génère `D:\Claude\KEEGO\dist\KEEGO-Portable`, ~75 Mo, 90+ fichiers).
Contenu : `KEEGO.exe`, `keego-cli.exe` (copie renommée de `keepassxc-cli.exe`), DLL Qt et vcpkg, runtime MSVC en déploiement local,
`.portable`, licences (`COPYING`, `LICENSE.*`), `LISEZMOI-KEEGO.txt` (mention « fork non officiel »), `VERSION.txt`, `SHA256SUMS.txt`.
`keego-proxy.exe` (messagerie native du navigateur) et le dossier `extension-navigateur\` sont inclus depuis l'ajout de l'extension KEEGO Browser (voir `docs/keego-browser-extension.md`) ; l'intégration reste désactivée par défaut.

## Vérifications effectuées
- Build : `BUILD_OK` ; `KPXC_FEATURE_UPDATES:BOOL=OFF` confirmé dans le cache CMake.
- Tests : 43/43 hors `testcli` réussis (`-j 8`). `testcli` est **intermittent** (voir `baseline-tests.md`) : même comportement sur la base non modifiée (2 échecs sur 5 en lancement direct), cas `testClip` (presse-papiers système). Une fois, `testEdit` a aussi échoué dans la suite complète, puis 10/10 réussites en isolé sur la base et sur KEEGO ; cause non établie.
- Paquet testé avec un `PATH` réduit à System32 (donc sans Qt, vcpkg ni Visual Studio) :
  - `keego-cli db-create`, `add`, `ls`, `show` sur une vraie base `.kdbx` : fonctionne (mot de passe de test, base supprimée ensuite).
  - `KEEGO.exe` démarre, fenêtre titrée « KEEGO », écrit `config\keepassxc.ini` et `keepassxc_local.ini` dans le dossier du paquet.
  - `%APPDATA%\KEEGO` non créé ; `%APPDATA%\KeePassXC` d'une installation existante non modifié.

## Limites et points ouverts
- **Interface** : de nombreux textes affichent encore « KeePassXC » (menus, À propos, écran d'accueil, messages, traductions). Rebranding complet à planifier, avec conservation des crédits d'origine.
- **Avertissement « version de développement »** affiché au démarrage (la base est un snapshot de `develop`, pas la 2.8.0 publiée). Envisager de repartir du tag `2.8.0` pour une version stable.
- **Fichiers de config** nommés `keepassxc*.ini` (inchangé volontairement pour limiter les écarts avec l'amont).
- **Navigateur** : nom d'hôte natif, tube local et extension autorisée sont propres à KEEGO (voir `docs/keego-browser-extension.md`). L'extension officielle KeePassXC-Browser n'est plus acceptée.
- Champs KDBX « Generator » (`KeePassXC`), User-Agent HIBP et libellé TOTP par défaut portent encore le nom amont.
- Aucun test avec une vraie clé USB amovible ; les chemins de bases récentes sont probablement absolus (lettre de lecteur variable).
- Non signé (Authenticode), pas d'installateur, pas d'icône KEEGO, Windows x64 seulement.
- Tests jamais exécutés sur une machine vierge sans runtime : le runtime MSVC est inclus, mais non vérifié hors de cette machine.
