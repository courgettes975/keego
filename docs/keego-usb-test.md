# Test du paquet KEEGO Portable sur clé USB

Date : 2026-11-27. Paquet : `KEEGO-Portable` (commit 68bca657). Support : SanDisk Cruzer Edge 29 Go, USB, exFAT, lecteur `E:`.
Statut : **testé manuellement** sur un seul support. Non automatisé.

## Résultats
| Vérification | Résultat |
|---|---|
| Copie du paquet (105 fichiers, ~75 Mo) | 28,6 s ; empreintes SHA-256 conformes à `SHA256SUMS.txt` (0 écart) |
| Lancement `KEEGO.exe` depuis la clé, `PATH` réduit à System32 | OK, fenêtre « KEEGO » |
| Configuration écrite sur la clé (`config\`) | Oui : `keepassxc.ini`, `keepassxc_local.ini` |
| Écriture dans `%LOCALAPPDATA%\KEEGO` | Non |
| Écriture dans `%APPDATA%\KEEGO` pendant ce test | Non (voir note ci-dessous) |
| `%APPDATA%\KeePassXC` (installation existante) | Inchangé |
| CLI : création, ajout, relecture dans un nouveau processus, mauvais mot de passe | OK ; base `.kdbx` valide (signature `03 D9 A2 9A 67 FB 4B B5`), 1822 octets |
| GUI : ouverture de la base de la clé, déverrouillage, fermeture | OK ; fermeture propre, base intacte et relisible |
| Fichiers `.lock` ou temporaires laissés sur la clé | Aucun |

Note : un dossier `%APPDATA%\KEEGO` existe, daté de 12:42, antérieur au test USB. Il vient de mes lancements précédents de l'exécutable de build **sans** `.portable`. Il n'a pas été modifié pendant le test USB. Il peut être supprimé.

## Défaut confirmé : lettre de lecteur variable
Le code (`DatabaseTabWidget::updateLastDatabases`, `src/gui/DatabaseTabWidget.cpp`) mémorise des chemins **absolus** :
`LastDatabases=E:\KEEGO-Portable\data\test-usb.kdbx` dans `config\keepassxc_local.ini`.

Simulation (`subst X:` sur une copie du paquet, base absente de `E:`) : KEEGO démarre sans planter mais affiche
« Échec d'ouverture de E:\KEEGO-Portable\data\test-usb.kdbx » et propose ce chemin périmé dans les bases récentes.
Conséquence : si Windows attribue une autre lettre à la clé, l'ouverture automatique des dernières bases échoue ; il faut rouvrir la base à la main.

Correctif à concevoir (phase suivante) : stocker les chemins relatifs au dossier de l'application en mode portable, avec repli sur le chemin absolu, tests unitaires à l'appui.

## Limites de ce test
- Un seul support USB, exFAT. NTFS/FAT32, autres machines, clé en lecture seule, retrait à chaud : non testés.
- La simulation de changement de lettre utilise `subst`, pas un vrai changement de lettre de lecteur.
- Débit et temps de dérivation de clé non mesurés sur une clé lente.
- Le paquet testé contenait un dossier `config\` résiduel de mes essais ; il a été retiré de la clé avant le test. `make-portable.ps1` doit être exécuté sur un dossier de sortie où `KEEGO.exe` n'a jamais été lancé (à corriger : ne pas lancer l'application dans `dist`).
- Les actions de l'interface ont été pilotées par UI Automation ; l'aspect visuel n'a pas été relu à l'œil.
- Le test GUI a, par erreur de mon script, envoyé une frappe qui a ouvert l'éditeur d'entrée ; aucune modification n'a été enregistrée (base relue intacte).

Données de test (base, config) supprimées de la clé après le test ; le paquet reste sur `E:\KEEGO-Portable`.
