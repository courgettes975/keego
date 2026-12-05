# Paquet Debian de KEEGO

Paquet `keego_<version>_amd64.deb` pour Debian 13 « trixie » (amd64). Il s'installe à côté d'un éventuel KeePassXC, sans partager ses fichiers ni ses réglages.

## Construire (depuis Windows)

Prérequis : Docker Desktop démarré. Rien n'est installé sur le poste : tout se passe dans un conteneur `debian:trixie`.

```powershell
.\utils\keego\make-deb.ps1 -OutDir D:\Claude\KEEGO\dist\linux
```

Sortie : `keego_<version>_amd64.deb`, son empreinte `.sha256` et `tests-linux.txt` (résultat des tests). `-SkipTests` saute la compilation et l'exécution des tests. Le script Linux appelé est `utils/keego/linux/build-deb.sh` ; il peut aussi être lancé directement sur une Debian 13 (en root, il installe les dépendances de construction avec `apt-get`).

Le paquet dépend des versions de Qt (6.8) et Botan (3.12) de Debian 13 ; les dépendances sont calculées par `dpkg-shlibdeps` à partir des bibliothèques réellement liées.

## Installer

```sh
sudo apt install ./keego_2.8.0-keego0.1_amd64.deb
```

`apt` installe aussi les dépendances. Désinstaller : `sudo apt remove keego`.

## Contenu

| Emplacement | Rôle |
|---|---|
| `/opt/keego/` | tout le programme (`bin/keego`, `bin/keepassxc-cli`, `bin/keego-proxy`, traductions, listes de mots) |
| `/usr/bin/keego`, `keego-cli`, `keego-proxy` | liens vers `/opt/keego/bin` |
| `/usr/share/applications/org.keego.KEEGO.desktop` | entrée du menu des applications |
| `/usr/share/icons/hicolor/*/apps/org.keego.KEEGO.*` | icône |
| `/usr/share/doc/keego/` | licences, version et commit |

- Réglages de l'utilisateur : `~/.config/keego/` et `~/.local/state/keego/` (jamais `~/.config/keepassxc`).
- Aucun fichier commun avec le paquet `keepassxc` : les deux peuvent être installés ensemble. KEEGO s'enregistre sur D-Bus sous `org.keego.KEEGO.MainWindow`, son démarrage automatique (s'il est activé) sous `~/.config/autostart/org.keego.KEEGO.desktop`.
- Aucun script de maintenance (`preinst`, `postinst`...) : rien ne s'exécute en root à l'installation. Aucun service, aucune tâche planifiée, aucune vérification de mise à jour, aucune télémétrie.
- Le paquet n'est pas signé ; vérifier l'empreinte SHA-256 fournie avec le fichier.

## Limites sous Linux

Fonctions de KEEGO propres à Windows, sans effet sous Linux : lecture des fichiers PKCS#12 (`.p12`/`.pfx`) du coffre de certificats, inventaire PKI matérielle (PIV, PKCS#11), vérification des signatures Authenticode, FIDO2 hmac-secret (API WebAuthn de Windows). Le déverrouillage rapide par polkit n'est pas configuré (sa règle n'est pas installée).

## Vérifié

Le 5 décembre 2026, conteneur `debian:trixie` :
- tests unitaires (utilisateur ordinaire, locale UTF-8, sans affichage) : 58 sur 59 réussis. `testcli` échoue sur `testClip` faute de programme de presse-papiers dans le conteneur (même test en échec sous Windows). Les tests propres à Windows (PKCS#11, Authenticode) sont ignorés ;
- installation sur une Debian 13 vierge avec le paquet `keepassxc` de Debian (2.7.10) : aucun fichier commun, `keego --version`, `keego-cli --version` et `dpkg --verify` corrects, une base créée avec `keego-cli` écrit ses réglages dans `~/.config/keego` (aucun `~/.config/keepassxc`), `apt remove keego` retire `/opt/keego` et laisse KeePassXC intact.

Non vérifié : l'interface graphique sur un vrai bureau Linux (GNOME, KDE...), l'extension navigateur sous Linux, le démarrage automatique.
