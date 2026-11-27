# Organisation du paquet portable KEEGO

Branche : `feature/08-dev-vault`.

## Structure
```
KEEGO-Portable\
  KEEGO.exe                  lanceur (149 Ko, aucune DLL : runtime C statique, KERNEL32 et USER32 seulement)
  KEEGO-fichiers\
    KEEGO-app.exe            l'application
    keego-cli.exe            ligne de commande
    *.dll, platforms\, styles\, imageformats\ ...   Qt, Botan, runtime MSVC
    share\translations\      traductions
    .portable                active le mode portable (config dans KEEGO-fichiers\config)
    LISEZMOI-KEEGO.txt, VERSION.txt, licences, SHA256SUMS.txt, KEEGO.cat, KEEGO-signing.cer
```
À la racine : uniquement `KEEGO.exe` et `KEEGO-fichiers`.

## Pourquoi un lanceur
Windows cherche les DLL de Qt dans le dossier de l'exécutable. Une application dont les DLL sont dans un sous-dossier ne démarre pas sans artifice. Le lanceur (`utils/keego/launcher/KeegoLauncher.cpp`, environ 100 lignes) :
- calcule le dossier de `KEEGO.exe`, vérifie que `KEEGO-fichiers\KEEGO-app.exe` existe (sinon message d'erreur clair) ;
- démarre l'application avec la **même ligne de commande** (fichiers à ouvrir inclus) et le même dossier courant ;
- attend sa fin et renvoie son code de sortie.
Il ne lit ni n'écrit aucun fichier, n'ouvre aucune connexion réseau, ne charge aucune bibliothèque, ne touche pas au registre.

## Conséquences à connaître
- Deux processus : le lanceur (sans fenêtre, léger) et `KEEGO-app.exe` (l'application, visible dans le gestionnaire de tâches sous ce nom).
- L'instance unique de KeePassXC continue de fonctionner : lancer `KEEGO.exe ma-base.kdbx` alors qu'une instance tourne transmet la base à cette instance, et le second lanceur se termine.
- Les chemins relatifs mémorisés (mode portable) sont relatifs à `KEEGO-fichiers`.
- Le démarrage automatique avec Windows, s'il est activé, pointe vers `KEEGO-app.exe` et non vers le lanceur.
- `keego-cli.exe` est dans le dossier, pas à la racine.
- Le dossier `KEEGO-fichiers` doit rester à côté de `KEEGO.exe`.

## Signature et vérification
Les deux exécutables sont signés (certificat auto-signé de développement, voir `keego-code-signing.md`). La liste d'empreintes et le catalogue signé sont dans `KEEGO-fichiers` et couvrent tout le paquet, lanceur compris :
```powershell
utils\keego\verify-package.ps1 -Package <racine du paquet> -ExpectedThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F
```
Après un premier lancement, `KEEGO-fichiers\config` apparaît : la vérification le signale comme fichier hors liste (voir `keego-code-signing.md`).

## Essais faits
Paquet assemblé et vérifié conforme (8 fichiers signés par KEEGO, 36 par des tiers) ; lancement de `KEEGO.exe "dup.kdbx"` sur une copie : l'application s'ouvre sur cette base, la configuration est créée dans `KEEGO-fichiers\config` et non à la racine ; arrêt propre.
Non essayés : démarrage depuis une clé USB, chemin contenant des espaces ou des accents, comportement si le dossier manque (message d'erreur écrit mais non affiché lors des essais), antivirus tiers.
