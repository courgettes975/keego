# Audit du dépôt amont

Source : https://github.com/keepassxreboot/keepassxc (cloné 2026-11-27, remote `upstream`)

| Point | Constat |
|---|---|
| Branche par défaut | `develop` |
| Version dans CMakeLists.txt | 2.8.0 |
| Tags récents | 2.8.0, 2.8.0-beta1, 2.7.12, 2.7.11, 2.7.10 … |
| Sous-modules | aucun (`.gitmodules` absent) |
| Gestion des dépendances | vcpkg (manifeste `vcpkg.json`, baseline `1600ce2b…`) |
| Dépendances | Qt 6 (≥ 6.2.4), Botan (≥ 2.19.1), minizip, libqrencode, readline, zlib ; Linux/BSD : libusb, libxi, libxtst, libxkbcommon |
| Build | CMake ≥ 3.16, C++20 |
| Organisation | `src/` (core, crypto, format, gui, browser, fdosecrets, keeshare, sshagent, totp, quickunlock, yubikey…), `tests/`, `share/`, `cmake/`, `utils/`, `snap/`, `.github/` (CI), `.tx/` (Transifex) |
| Mode portable | **déjà pris en charge** : `Config::isPortable()` (`src/core/Config.cpp`) active le mode si un fichier `.portable` accompagne l'exécutable ; config alors stockée à côté (`keepassxc.ini`) |

## Implication pour KEEGO
Le mode portable USB repose sur un mécanisme amont existant ; KEEGO l'activera par défaut via un fichier
`.portable` livré dans le paquet, avec un répertoire de données distinct de KeePassXC.

## À auditer ensuite (non encore fait)
Format KDBX (`src/format`), protection mémoire (`src/crypto`, `src/core/Clipboard`), FIDO2/YubiKey,
passkeys, TOTP, agent SSH, intégration navigateur, CI `.github/workflows`, structure `tests/`.
