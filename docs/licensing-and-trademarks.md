# Licences et marques — KEEGO

Statut : **première analyse, à valider juridiquement**.

## Licence de KEEGO : GPL, pas MIT (décision)
- KEEGO reste sous **GNU GPL version 2 ou version 3, au choix**. Un passage sous MIT a été demandé puis écarté.
- Pourquoi : KEEGO est un fork de KeePassXC, sous GPL. Seuls les détenteurs du droit d'auteur du code d'origine (les nombreux contributeurs de KeePassXC) pourraient en changer la licence. Le code ajouté par KEEGO qui est lié à ce code forme avec lui une seule œuvre, qui doit rester sous GPL. Remplacer les fichiers de licence par un texte MIT ne changerait rien juridiquement.
- Ce que cela permet : utiliser, copier, étudier, modifier et redistribuer KEEGO, gratuitement ou non. Si on le redistribue, modifié ou non, c'est sous la même GPL, avec le code source correspondant et les mentions de droit d'auteur.
- Ce que cela ne permet pas : distribuer KEEGO ou une version modifiée sous MIT, ou en code fermé.
- Où la note est visible : `LICENCE-KEEGO.txt` (livré dans les paquets), `README-KEEGO.md`, la fenêtre « À propos » du bureau et les réglages de l'app iPhone/iPad.
- Une partie écrite à part, sans aucun code de KeePassXC et sans lien avec lui, pourrait recevoir une autre licence (MIT par exemple). Il n'en existe pas aujourd'hui.
- App Store : la GPL et les conditions de l'App Store peuvent entrer en conflit (cas connu de VLC pour iOS). Point ouvert, à faire vérifier avant toute diffusion.
- Ce texte n'est pas un avis juridique.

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

## Mise à jour phase 3 (interface)
- Les icônes d'application (`keepassxc*.svg`, `keepassxc.ico`) sont désormais des œuvres originales du fork (GPL-2 ou GPL-3) ; le logo et les icônes de l'application issus de KeePassXC (LGPL, L. Stella) ne sont plus utilisés par KEEGO. Les icônes d'actions (Material Design Icons, etc.) restent celles de l'amont avec leurs licences.
- Le nom « KeePassXC » n'apparaît plus comme nom de produit dans l'interface ; il reste dans les crédits, les noms « KeePassXC-Browser / -Proxy » et la mention « fork non officiel ».
- À vérifier toujours : la politique d'usage de la marque KeePassXC pour les mentions descriptives.
