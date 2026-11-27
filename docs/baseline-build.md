# Compilation de référence (non modifiée)

Statut : **compilé** (amont 2.8.0, sans modification). Date : 2026-11-27.

## Chaîne utilisée
| Outil | Version | Source |
|---|---|---|
| Visual Studio Community 2026 (MSVC x64, SDK 10.0.26100.0) | 18.12 | préinstallé |
| CMake | 4.4.4 | winget `Kitware.CMake` |
| Ninja | 1.13.2 | winget `Ninja-build.Ninja` |
| vcpkg | 2026-10-29-139f2e53 | clone de https://github.com/microsoft/vcpkg dans `D:\Claude\KEEGO\vcpkg` |
| Qt | 6.8.3 `win64_msvc2022_64` (+ qtimageformats) | aqtinstall 3.3.0 dans un venv, installé dans `D:\Claude\KEEGO\tools\Qt` |
| Botan | 3.12.0 | vcpkg (manifeste du dépôt) |

Qt vient d'aqtinstall (binaires officiels qt.io) plutôt que de `-DWITH_BUILD_QT=ON`, qui compile Qt via vcpkg pendant des heures.

## Commande exacte
Script : `D:\Claude\KEEGO\tools\build-baseline.cmd` (hors dépôt), qui initialise `vcvars64.bat` puis exécute :
```
cmake -S . -B D:/Claude/KEEGO/build-baseline -G Ninja -DCMAKE_BUILD_TYPE=Release
  -DCMAKE_TOOLCHAIN_FILE=D:/Claude/KEEGO/vcpkg/scripts/buildsystems/vcpkg.cmake
  -DCMAKE_PREFIX_PATH=D:/Claude/KEEGO/tools/Qt/6.8.3/msvc2022_64
  -DWITH_XC_ALL=ON -DWITH_TESTS=ON -DKPXC_FEATURE_DOCS=OFF
cmake --build D:/Claude/KEEGO/build-baseline
```

## Écarts par rapport à la configuration par défaut
- `KPXC_FEATURE_DOCS=OFF` : la documentation hors ligne exige `asciidoctor`, absent.
- `WITH_XC_ALL=ON` : à revoir, cette option n'apparaît plus dans la liste des `option()` de `CMakeLists.txt` 2.8.0 (remplacée par les `KPXC_FEATURE_*`, tous à ON par défaut). CMake l'ignore sans effet.

## Résultat
Build terminé (580 étapes Ninja, message `BUILD_OK`). Binaires produits :
`build-baseline\src\keepassxc.exe` (6,2 Mo) et `build-baseline\src\cli\keepassxc-cli.exe` (2,7 Mo).
Non lancé manuellement : exécution graphique et mode portable non encore vérifiés.

Tests : voir `baseline-tests.md`.
