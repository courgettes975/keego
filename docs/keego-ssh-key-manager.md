# Gestionnaire de clés SSH KEEGO

Branche : `feature/07-ssh-key-manager`. Extension KEEGO, optionnelle, non officielle.

## 1. Ce que KeePassXC faisait déjà (non refait)
- Génération Ed25519 / RSA / ECDSA depuis l'éditeur d'une entrée (onglet « Agent SSH »), affichage et copie de la clé publique de cette entrée.
- Agent SSH (Pageant, OpenSSH ou les deux) : ajout à l'ouverture de la base, retrait à la fermeture, confirmation, durée de vie. **Inchangé.**
- Clé privée = pièce jointe d'une entrée, liée par la pièce jointe `KeeAgent.settings` (compatible KeeAgent).

## 2. Ce que le gestionnaire ajoute
Base de données > Relevés > **Clés SSH** :
- **Inventaire** de toute la base : nom, type, empreinte SHA-256 (format `ssh-keygen -l`), commentaire, date d'expiration (rouge si expirée), agent configuré oui/non. Sont listées les clés choisies par `KeeAgent.settings` et les pièces jointes d'entrées qui sont des fichiers de clé privée lisibles (sans réglage d'agent). La corbeille est ignorée.
- **Générer…** : type (Ed25519, RSA 2048/3072/4096, ECDSA 256/384/521), commentaire (`utilisateur@machine` par défaut) et **expiration** (365 jours par défaut, « Jamais » possible). Crée une entrée dans un groupe « Clés SSH » : pièces jointes `id_<type>` (clé privée) et `id_<type>.pub`, réglages d'agent configurés, clé publique dans les notes, tag `ssh`, date d'expiration de l'entrée.
- **Importer…** : fichier de clé privée (OpenSSH ou PEM). Le fichier est stocké tel quel sous son nom d'origine. Une clé déjà présente (même empreinte) est refusée.
- **Copier la clé publique / l'empreinte**, **Enregistrer la clé publique…** (fichier `.pub` prêt pour `authorized_keys`).
- **Exporter la clé privée…** : écrit la clé **sans chiffrement** dans un fichier, après un avertissement explicite (réponse par défaut : Non).

## 3. Sécurité : limites
- Une clé générée n'a **pas de phrase secrète propre** (le format OpenSSH chiffré n'est pas produit) : elle n'est protégée que par la base, comme toute pièce jointe. Une clé exportée est en clair.
- Une clé chiffrée à l'ancien format (PEM chiffré) est listée mais sans type ni empreinte : la partie publique n'est pas lisible sans la phrase secrète. Elle n'est jamais déchiffrée par le gestionnaire.
- L'expiration d'une entrée est un rappel (recherche « expirée », message à l'ouverture, couleur dans la liste) : **elle ne retire pas la clé de l'agent ni du serveur**. Faire tourner une clé reste une action manuelle (régénérer, publier la nouvelle clé publique, retirer l'ancienne des `authorized_keys`).
- Rien n'est envoyé sur le réseau ; l'état de l'agent n'est pas interrogé (la colonne « Agent » indique seulement si l'entrée est configurée pour lui).
- Le fichier `.pub` et l'export privé sont écrits avec les droits par défaut de Windows : à protéger par l'utilisateur.
- Non couvert : DSA (hérité), clés FIDO2 `sk-*`, certificats OpenSSH, import depuis `~/.ssh`, gestion des `authorized_keys`, test avec un vrai agent.

## 4. Tests
`tests/TestSshKeyManager.cpp` (13 cas) : génération Ed25519/RSA/ECDSA (types, empreintes SHA-256/MD5, clé publique, commentaire, pièces jointes, réglages d'agent), tailles refusées sans rien créer, expiration, import aller-retour (empreinte identique, fichier inchangé), fichiers invalides ou trop gros, doublons, clé chiffrée (listée sans empreinte), pièce jointe sans réglage d'agent, entrées ordinaires et corbeille ignorées.
`tests/TestSshKeysReport.cpp` : lignes, expiration, état des boutons de la page.
Non testé : boîtes de dialogue de fichier, génération par l'interface, agent SSH réel.
