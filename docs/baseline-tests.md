# Tests de référence (amont non modifié, KeePassXC 2.8.0)

Date : 2026-11-27. Plateforme : Windows 11, MSVC (VS 2026), Qt 6.8.3, Botan 3.12.0 (vcpkg).

## Commande de référence
```powershell
# PATH : Qt\bin et build\vcpkg_installed\x64-windows\bin ; NE PAS définir QT_QPA_PLATFORM=offscreen
ctest --test-dir D:\Claude\KEEGO\build-baseline --output-on-failure -j 8 --timeout 180
```

## Résultat
**44 tests sur 44 réussis**, en `-j 8` comme en `-j 1`, avec la plateforme Qt Windows réelle.

## Historique du diagnostic de `testcli`
Un premier passage avec `QT_QPA_PLATFORM=offscreen` donnait 43/44 : seul `testcli` échouait.

- Seul le cas `TestCli::testClip()` échoue (82 réussis, 1 échec, 1 ignoré). Il vérifie le presse-papiers système via `clip.exe`.
- Sous `offscreen`, `QClipboard` ne voit pas le presse-papiers Windows : `clipboard->text()` reste vide (`TestCli.cpp:657`). Échec **dû à mon réglage de test, pas au code**.
- Avec la plateforme Windows réelle, `testcli` passe sous ctest.
- Le produit est correct : `keepassxc-cli clip` sur `/General/Unicode` place bien `¯\_(ツ)_/¯` dans le presse-papiers (vérifié par `Get-Clipboard`). `clip.exe` accepte l'UTF-16 envoyé par `Utils::clipText` (`src/cli/Utils.cpp`).

## Réserve (non résolue)
Lancé **directement** (`tests\testcli.exe`), `testClip` a échoué par intermittence à des lignes différentes (657, 670, 686) sur 4 essais, et réussi sur 2. Hypothèse non vérifiée : concurrence sur le presse-papiers système (ce test écrit dans un état global partagé avec tout autre processus). Traiter `testClip` comme **sensible à l'état du presse-papiers** : ne pas l'utiliser comme seul garde-fou, et ne pas manipuler le presse-papiers pendant l'exécution.

Journaux bruts : `D:\Claude\KEEGO\tools\` (hors dépôt).
