# Installateur Windows de KEEGO

KEEGO existe en deux formes sous Windows :
- **portable** (`KEEGO-Portable`, voir `utils/keego/make-portable.ps1`) : dossier à copier n'importe où, réglages dans `KEEGO-fichiers\config` ;
- **installée** (`KEEGO-<version>-Setup.exe`) : installation classique, réglages dans `%APPDATA%\KEEGO` et `%LOCALAPPDATA%\KEEGO`.

Les deux contiennent exactement les mêmes fichiers, sauf le marqueur `.portable`, absent de la version installée.

## Construire

Prérequis : Inno Setup 6 (`winget install JRSoftware.InnoSetup`), plus ce qu'il faut pour le paquet portable (build, Qt, vcpkg, SDK Windows pour signer).

```powershell
.\utils\keego\make-installer.ps1 -BuildDir D:\Claude\KEEGO\build-keego `
    -QtDir D:\Claude\KEEGO\tools\Qt\6.8.3\msvc2022_64 `
    -VcpkgBin D:\Claude\KEEGO\build-keego\vcpkg_installed\x64-windows\bin `
    -OutDir D:\Claude\KEEGO\dist -SignThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F -Build
```

Sortie : `KEEGO-<version>-Setup.exe` et `KEEGO-<version>-Setup.sha256`. Script Inno Setup : `utils/keego/installer/keego-setup.iss`.

- `-Build` compile d'abord le dossier de build (`cmake --build`) dans l'environnement Visual Studio (trouvé par `vswhere`). Sans `-Build`, les binaires du build sont empaquetés tels quels.
- Ninja : le cache CMake retient le chemin absolu de `ninja.exe`. S'il a disparu (mise à jour ou désinstallation par winget), le script prend dans l'ordre : `-Ninja <chemin>`, le `ninja.exe` du PATH, celui de Visual Studio, celui téléchargé par vcpkg ; puis il met à jour `CMAKE_MAKE_PROGRAM` dans le cache.
- Le contenu du paquet ne dépend pas de la console utilisée : `dxcompiler.dll` et `dxil.dll` sont pris dans le SDK Windows même hors environnement Visual Studio, et `vc_redist.x64.exe` n'est jamais ajouté (le runtime MSVC est copié en local).

## Ce que fait l'installateur

- Par défaut, installation **pour l'utilisateur courant**, sans droits administrateur (`%LOCALAPPDATA%\Programs\KEEGO`). L'assistant propose aussi « pour tous les utilisateurs » (`Program Files`, élévation demandée).
- Raccourci dans le menu Démarrer, et sur le bureau si la case est cochée (décochée par défaut). Les raccourcis visent `KEEGO-fichiers\KEEGO-app.exe`, pour que l'icône épinglée à la barre des tâches reste celle de KEEGO.
- Association des fichiers `.kdbx` : **optionnelle, décochée par défaut**. Elle ajoute KEEGO à « Ouvrir avec » sans retirer KeePassXC.
- Ferme KEEGO s'il tourne depuis le dossier installé (avec l'accord de l'utilisateur) avant une mise à jour.
- Aucun réseau, aucune télémétrie, aucun service, aucune tâche planifiée.

## Désinstallation

Paramètres > Applications > KEEGO, ou « Désinstaller KEEGO » dans le menu Démarrer.
- Supprime les fichiers du programme, les raccourcis, l'association `.kdbx` et l'entrée de désinstallation.
- **Conserve** les réglages (`%APPDATA%\KEEGO`, `%LOCALAPPDATA%\KEEGO`) et, bien sûr, les bases de données.
- Retire l'enregistrement de l'extension navigateur (`org.keego.browser`, Chrome/Brave/Vivaldi, Chromium, Edge, Firefox) **seulement s'il pointe vers la version installée**. Une version portable de KEEGO utilise les mêmes clés : son enregistrement est laissé intact.

## Signature

Avec `-SignThumbprint`, les binaires KEEGO du paquet, l'installateur et le désinstallateur sont signés (Authenticode SHA-256, horodatage RFC 3161). Avec le certificat auto-signé de développement, Windows affiche « éditeur inconnu » ou un avertissement SmartScreen tant que ce certificat n'est pas approuvé sur le poste ; seul un certificat de signature de code émis par une autorité reconnue supprime cet avertissement.

## Vérifié

Le 4 décembre 2026, sous Windows 11, installation silencieuse pour l'utilisateur courant (`/VERYSILENT /CURRENTUSER /DIR=...`) : 301 fichiers installés, pas de `.portable`, entrée de désinstallation et raccourcis créés ; désinstallation silencieuse : entrée et raccourcis retirés, réglages utilisateur conservés. L'assistant graphique et l'installation « pour tous les utilisateurs » n'ont pas été essayés.

## Reconstruire la chaîne de build

Si `build-keego`, `tools\Qt` ou les outils de `vcpkg` ont disparu (c'est arrivé vers le 22 décembre 2026), voici ce qui a fonctionné le 23 décembre 2026 :

1. **vcpkg** : `git -C D:\Claude\KEEGO\vcpkg restore .` (le dossier `.git` suffit), puis `bootstrap-vcpkg.bat -disableMetrics`.
2. **Qt** : un venv Python **3.14** (Python 3.15 n'a pas de roues pour `inflate64` et `pybcj`, dépendances d'aqtinstall), puis `aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -m qtimageformats -O D:\Claude\KEEGO\tools\Qt`.
3. **Compilation** : `utils\keego\build-windows.cmd`. Les dépendances vcpkg (Botan, zlib, minizip, libqrencode, readline) sont revenues en quelques secondes du cache binaire de vcpkg ; sans ce cache, Botan se compile (plus long).
4. **Pièges rencontrés** : vcpkg télécharge son propre CMake et l'extrait avec le premier `tar` du PATH ; celui de Git ou de MSYS2 ne lit pas les zip et laisse une extraction incomplète (« expected this path to exist after extracting cmake »). Le script met donc `C:\Windows\System32` en tête du PATH. `vswhere.exe` doit aussi être dans le PATH.
5. **Inno Setup** : `winget install --id JRSoftware.InnoSetup --exact --version 6.7.3 --force --silent --location D:\Claude\KEEGO\tools\InnoSetup6`, puis `-Iscc D:\Claude\KEEGO\tools\InnoSetup6\ISCC.exe` pour `make-installer.ps1`. L'entrée winget peut rester enregistrée (vers un autre dossier) alors que les fichiers ont été vidés : `--force` réinstalle quand même. Winget ne proposait que la 6.7.3 le 23 décembre 2026.
6. **Tests** : mettre le dossier `bin` de Qt et `build-keego\vcpkg_installed\x64-windows\bin` dans le PATH avant `ctest`. `testcli` échoue par intermittence sur cette machine (1 à 3 cas selon l'essai : `testClip`, `testEdit`, `testDatabaseEdit`) ; les 56 autres programmes de test passent.
