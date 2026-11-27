# Licences et marques — KEEGO

Statut : **première analyse, à valider juridiquement**.

## Obligations confirmées (lecture de `COPYING`)
- Le programme est distribué sous **GPL-2 ou GPL-3 (au choix)**. Le fork reste sous GPL-2-or-3 ; aucun changement de licence.
- Fichiers tiers dans le dépôt : BSD-3 (CodeCoverage.cmake), LGPL-2.1 (FindBotan.cmake), MIT (GenerateProductVersion.cmake),
  LGPL-2 (icônes Lorenzo Stella), ainsi que LGPL-3, CC0, OFL, Nokia-LGPL-exception (fichiers `LICENSE.*`).
- Conserver toutes les notices de copyright et le fichier `COPYING` ; ne pas remplacer les auteurs d'origine.
- Redistribution binaire : fournir ou proposer le code source correspondant, y compris nos modifications.
- Qt (LGPL) et Botan (BSD-2) : liaison dynamique, fournir leurs licences dans le paquet.

## À vérifier
- Politique d'usage du nom et du logo « KeePassXC » (marque) : lire la politique du projet avant toute publication.
- Licences exactes de chaque dépendance vcpkg (génération de `THIRD_PARTY_NOTICES.md` après le premier build).
- Licence des futures dépendances (libfido2 BSD-2, etc.).

## Identité KEEGO
- Nom du produit : **KEEGO** (choisi par l'utilisateur) — pas de « KeePassXC » dans le nom affiché.
- Mention visible : « Fork non officiel de KeePassXC — non affilié au projet KeePassXC ».
- À remplacer : icônes et logos KeePassXC (les icônes LGPL peuvent être réutilisées avec attribution, mais ne doivent pas prêter à confusion).
- À différencier : identifiant d'application, nom d'exécutable (`keego.exe`), répertoire de configuration, canal de mise à jour (désactivé tant qu'aucun canal KEEGO n'existe — jamais celui d'amont).
