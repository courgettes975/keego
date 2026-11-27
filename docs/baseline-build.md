# Compilation de référence (non modifiée)

Statut : **bloqué** — chaîne de compilation absente (voir `environment-audit.md`).

## Prérequis à installer (autorisation requise, téléchargements)
1. CMake ≥ 3.16 et Ninja
2. Charge de travail Visual Studio « Développement Desktop en C++ » (+ Windows SDK) — Build Tools 2022 ou VS 2026
3. vcpkg (clone Git) — compile Botan, minizip, libqrencode, readline, zlib
4. Qt 6 : soit via vcpkg (`-DWITH_BUILD_QT=ON`, très long : plusieurs heures), soit installateur Qt (MSVC 2022 64 bits, ≥ 6.2.4)

## Commandes prévues (à exécuter une fois les outils présents)
```powershell
git clone https://github.com/microsoft/vcpkg D:\Claude\KEEGO\vcpkg
D:\Claude\KEEGO\vcpkg\bootstrap-vcpkg.bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE=D:/Claude/KEEGO/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DWITH_XC_ALL=ON -DWITH_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```
Les options exactes seront vérifiées dans `INSTALL.md` et `CMakeLists.txt` avant exécution.

## Résultats
Aucun — non exécuté.
