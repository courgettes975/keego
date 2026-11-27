# Tests de référence (amont non modifié, KeePassXC 2.8.0)

Date : 2026-11-27. Plateforme : Windows 11, MSVC (VS 2026), Qt 6.8.3, Botan 3.12.0 (vcpkg).

Commande :
```powershell
$env:QT_QPA_PLATFORM='offscreen'
ctest --test-dir D:\Claude\KEEGO\build-baseline --output-on-failure -j 8 --timeout 120
```

## Résultat
**43 tests sur 44 réussis (98 %).** Durée totale : 33,5 s.

## Échec préexistant
| Test | Statut | Remarque |
|---|---|---|
| `testcli` (#38) | échec après 30,3 s | Relancé seul (`tests\testcli.exe`), code de sortie 1 et aucune sortie capturée, même avec `-o -,txt`. Cause **non déterminée**. Hypothèses non vérifiées : lancement hors session interactive (`offscreen`), dépendance au terminal ou à un sous-processus. À investiguer avant de s'en servir comme garde-fou. |

Cet échec existe avant toute modification KEEGO. Il ne doit pas être attribué au fork.

Journal brut : `D:\Claude\KEEGO\tools\baseline-tests.log` (hors dépôt).
