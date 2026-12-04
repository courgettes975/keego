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
    -VcpkgBin D:\Claude\KEEGO\build-baseline\vcpkg_installed\x64-windows\bin `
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
