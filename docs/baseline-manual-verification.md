# Vérification manuelle de la base non modifiée (mode portable)

Date : 2026-11-27. Binaire : KeePassXC 2.8.0 compilé sans modification (`build-baseline`).

## Procédure
1. Dossier de test `D:\Claude\KEEGO\stage-baseline` : `keepassxc.exe`, `keepassxc-cli.exe`, déploiement Qt via `windeployqt --release --no-translations`, DLL vcpkg (`botan-3`, `minizip`, `qrencode`, `readline`, `z`).
2. Création d'un fichier vide `.portable` à côté de l'exécutable.
3. Lancement de `keepassxc.exe` (répertoire de travail = ce dossier), attente de 8 s, puis fermeture.

## Constats
| Vérification | Résultat |
|---|---|
| Le processus démarre et reste actif | Oui, fenêtre principale titrée « KeePassXC » |
| Configuration écrite dans `<dossier>\config\keepassxc.ini` | Oui (168 octets) |
| `%APPDATA%\KeePassXC` (installation KeePassXC existante) modifié | Non : dernière écriture inchangée (17/11/2026) |
| Code source concerné | `Config::isPortable()` et `Config::portableConfigDir()` (`src/core/Config.cpp`) |

Le mode portable amont fonctionne donc comme décrit : le dossier de configuration est `config\` à côté de l'exécutable.

## Non vérifié (à traiter avant toute promesse « fonctionne depuis une clé USB »)
- Aucun scénario avec base de données : ouverture, création, fermeture, rouverture.
- Chemins de bases mémorisés (derniers fichiers ouverts) : probablement absolus, donc cassés si la lettre de lecteur de la clé change. À confirmer dans le code.
- Fichier `keepassxc_local.ini` : non créé pendant cette courte session.
- Exécution depuis un vrai support USB amovible (droits d'écriture, vitesse).
- Vérification visuelle approfondie (seul le titre de fenêtre a été lu, pas de capture d'écran).
- Fichiers temporaires ou traces écrits hors du dossier portable (par exemple `%TEMP%`, presse-papiers).
- Installateur : le mode `.portable` n'est pas désactivé par défaut dans le paquet amont ; KEEGO devra l'activer d'office.

Statut de la base amont : **compilé, testé automatiquement (44/44), testé manuellement (démarrage portable)**. Rien n'est encore validé pour KEEGO.
