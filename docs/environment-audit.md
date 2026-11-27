# Audit de l'environnement local (KEEGO)

Date : 2026-11-27 — statut : **en cours / bloqué sur la chaîne de compilation**

## Machine
| Élément | Valeur |
|---|---|
| OS | Windows 11 Business 10.0.26300, 64 bits |
| CPU / RAM | Intel Core i5-13400 / 63,6 Go |
| Disque D: | ~1,16 To libres |

## Outils
| Outil | État |
|---|---|
| Git | 2.55.0.windows.5 — présent |
| GitHub CLI (gh) | présent |
| Python | 3.15.2 — présent |
| Node.js | présent |
| Visual Studio | Community 2026 (18.12) et Build Tools 2022 (17.14) — présents ; **workload C++ à confirmer** (`cl` absent du PATH hors Developer Prompt) |
| CMake | **ABSENT** (≥ 3.16 requis) |
| Ninja | **ABSENT** |
| Qt 6 (≥ 6.2.4) | **ABSENT** (ni C:\Qt ni D:\Qt) |
| vcpkg | **ABSENT** (dépendances amont : botan, minizip, libqrencode, readline, zlib) |
| Conan, WiX, 7-Zip | ABSENT |
| clang-tidy, cppcheck | ABSENT |

## Conséquence
La compilation de référence (section 3.3 du cahier des charges) **ne peut pas démarrer** tant que
CMake, Ninja, Qt 6 et vcpkg ne sont pas installés. Voir `docs/baseline-build.md`.

## Capacité d'exécution des tests
Non vérifiée (aucun binaire compilé).
