# KEEGO

**KEEGO est un fork NON OFFICIEL de [KeePassXC](https://github.com/keepassxreboot/keepassxc).**
Il n'est ni affilié, ni approuvé, ni soutenu par le projet KeePassXC. « KeePassXC » est le nom de ce projet amont ; KEEGO est une application distincte.

Dépôt : <https://github.com/courgettes975/keego>. Base : KeePassXC 2.8.0 (branche `develop`). Licence : **GNU GPL version 2 ou version 3, au choix**, comme l'amont (voir `LICENCE-KEEGO.txt`, `COPYING` et `LICENSE.*`). KEEGO n'est pas sous licence MIT.

> **Statut : version de développement, non auditée.** Ne remplacez pas votre gestionnaire actuel sans sauvegarde de vos bases. Aucun audit indépendant n'a été fait (voir `docs/security-audit-fido2.md`).

## Ce que KEEGO ajoute à KeePassXC

Tout est optionnel et documenté ; le format de base reste du KDBX standard (les ajouts utilisent des attributs personnalisés, des pièces jointes ou des données publiques KDBX 4 documentées).

| Fonction | Où | Document |
|---|---|---|
| Version portable (clé USB), chemins relatifs | paquet `KEEGO.exe` + dossier `KEEGO-fichiers` | `docs/keego-phase1-identity-portable.md`, `docs/keego-portable-relative-paths.md`, `docs/keego-package-layout.md` |
| Thème clair/sombre, icônes colorées, interface en français | partout | `docs/keego-phase3-ui.md` |
| Clé de sécurité FIDO2 (hmac-secret) comme composant de clé, avec clés de secours | réglages de la base, déverrouillage | `docs/hardware-keys-yubikey-feitian.md`, `docs/security-audit-fido2.md` |
| Recherche et suppression de doublons (corbeille) | Entrées > Rechercher les doublons | |
| Presse-papiers par type de secret (délais, confirmation optionnelle) | Outils > Paramètres > Sécurité | |
| Coffre de certificats (PEM, DER, PKCS#12) avec alertes d'expiration | menu Spécial | `docs/keego-certificate-vault.md` |
| Gestionnaire de clés SSH (génération, import, export de la clé publique, expiration) | menu Spécial | `docs/keego-ssh-key-manager.md` |
| Coffre développeur (clés d'API, jetons, chaînes de connexion, fichiers `.env`) | menu Spécial | `docs/keego-dev-vault.md` |
| Centre de sécurité matériel (YubiKey, Feitian, TPM, Windows Hello) | menu Spécial | |
| Gestion PKI : inventaire des certificats de cartes PIV et de jetons PKCS#11 (sans PIN), détails X.509, diagnostic, association à une entrée | menu Spécial | `docs/keego-hardware-pki.md` |
| Extension navigateur Chrome/Edge/Brave (enregistrement des comptes sur confirmation, remplissage identifiant, mot de passe, TOTP, identité et adresse) | Outils > Paramètres > Intégration navigateur (désactivée par défaut) | `docs/keego-browser-extension.md` |
| Signature Authenticode du paquet, catalogue signé, script de vérification | `utils/keego/` | `docs/keego-code-signing.md` |

**Pas fait** : génération de clés et de demandes de certificat sur un jeton, utilisation d'un PIN, signature (la gestion PKI est un inventaire en lecture seule des certificats publics).

## Principes

- Aucune porte dérobée, aucune télémétrie cachée, aucun secret dans les journaux.
- Pas de réseau par défaut : la vérification de mise à jour est désactivée.
- Rien n'est déclaré terminé sans compilation, tests et vérification manuelle ; les limites sont écrites dans les documents.
- Les extensions du format sont optionnelles, versionnées et documentées.

## Compiler (Windows)

Voir `docs/baseline-build.md` : Visual Studio (composant C++), CMake, Ninja, Qt 6.8, vcpkg (manifeste `vcpkg.json`). Assemblage et signature du paquet : `utils/keego/make-portable.ps1`, vérification : `utils/keego/verify-package.ps1`.

Les tests : `ctest` dans le dossier de build (le test `testcli` est intermittent, y compris sur l'amont : voir `docs/baseline-tests.md`).

## Signature des binaires

Les paquets sont signés avec un certificat **auto-signé** de développement : Windows affichera un éditeur inconnu. La confiance repose sur l'empreinte du certificat, à comparer par un canal indépendant (voir `docs/keego-code-signing.md`). Aucun binaire n'est publié dans ce dépôt.

## Licences et marques

**KEEGO est un logiciel libre sous GNU GPL version 2 ou version 3 (au choix).** Il est dérivé de KeePassXC, qui est sous GPL : il doit donc rester sous GPL, et un passage à une licence plus permissive (MIT par exemple) n'est pas possible sans l'accord de tous les détenteurs du droit d'auteur du code d'origine.

- Vous pouvez utiliser, copier, étudier, modifier et redistribuer KEEGO.
- Si vous le redistribuez, modifié ou non, c'est sous la même GPL, avec le code source correspondant et les mentions de droit d'auteur d'origine.
- Il n'y a aucune garantie. KEEGO n'est ni affilié ni approuvé par le projet KeePassXC.

Voir `LICENCE-KEEGO.txt` et `docs/licensing-and-trademarks.md`. Le code amont reste sous ses licences et ses mentions d'origine ; les modifications de KEEGO sont sous les mêmes licences.

## Documentation amont

Le fichier `README.md` d'origine de KeePassXC suit (son contenu décrit le projet amont).
