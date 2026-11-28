# Vérifications manuelles (interface et paquet)

Ce que des essais manuels, faits sur Windows 11, ont établi, et ce qui reste non essayé. Les tests automatiques sont décrits dans `docs/baseline-tests.md` et dans le document de chaque fonction.

## Essayé et conforme

| Point | Résultat |
|---|---|
| Démarrage depuis une clé USB (`KEEGO.exe` + `KEEGO-fichiers`) | démarre, crée `KEEGO-fichiers\config` |
| Chemin avec espaces et accents (`...\Dossier Testé é\KEEGO ù 1\`) | démarre, configuration créée dans ce dossier |
| Dossier `KEEGO-fichiers` absent | le lanceur affiche « Fichier introuvable : ... » avec le chemin attendu, sans planter |
| Import d'un certificat PEM par la boîte de fichier native | 1 certificat ajouté au coffre |
| Import d'un fichier `.env` | 1 secret ajouté au coffre développeur |
| Import d'une clé privée SSH (sans phrase secrète) | 1 clé ajoutée au gestionnaire SSH |
| Gestion PKI : lecture PIV et PKCS#11 (OpenSC) sur une clé Feitian, association à une entrée | voir `docs/keego-hardware-pki.md` |

La boîte de fichier est celle de Windows : pour l'automatiser, le chemin se colle (Ctrl+V) dans « Nom du fichier » ; le saisir au clavier par envoi de touches l'a corrompu.

## Non essayé

- **Agent SSH réel** : le service `ssh-agent` de Windows est désactivé sur la machine de test et l'activer demande les droits administrateur et change un réglage système ; ni Pageant ni autre agent n'était disponible. La création, l'import et l'export des clés sont testés ; leur chargement dans un agent ne l'est pas.
- **Boîtes d'export** (enregistrer la clé publique ou privée, exporter un `.env`, enregistrer un `.cer`) : le code est celui de l'import mais l'enregistrement par la boîte native n'a pas été essayé.
- **Import PKCS#12 avec mot de passe, clé SSH avec phrase secrète, `.env` volumineux** par l'interface (couverts par les tests unitaires, pas par un essai d'interface).
- **Extension navigateur** : chargement dans un vrai Chrome/Edge/Brave, association, remplissage et enregistrement sur de vrais sites (voir `docs/keego-browser-extension.md`) ; seul le protocole a été essayé de bout en bout par le proxy.
- Chemins très longs (plus de 260 caractères) et clés USB formatées en autre chose que NTFS/exFAT.

## Remarque sur les essais d'interface

Les essais d'interface par automatisation Windows (UIA) échouent parfois au déverrouillage de la base de démonstration : le champ du mot de passe reste grisé. Ce comportement n'a pas été expliqué ; il touche le banc d'essai, pas une action de l'utilisateur, et un redémarrage avec une base recréée règle le cas.
