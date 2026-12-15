# KEEGO pour iPhone et iPad (version 0.1, experimentale)

Application tactile **en lecture seule** qui ouvre une base KeePass (.kdbx) choisie dans l'app **Fichiers** d'iOS.
Si l'app OneDrive est installee sur l'appareil, OneDrive apparait dans Fichiers : la base s'ouvre donc depuis OneDrive.

## Ce que fait l'application

- Ouvre une base KDBX 3 / 4 avec mot de passe et, en option, un fichier cle.
- Liste les entrees (recherche), affiche le detail, copie le nom d'utilisateur, le mot de passe et le code TOTP.
- Ouvre aussi une base protegee par une cle FIDO2 KEEGO **si elle a un mot de passe de secours** : le mot de passe de secours deverrouille alors la base.
- Verrouille a l'instant ou l'app passe en arriere-plan, et apres 5 minutes sans toucher l'ecran.
- Efface le presse-papiers 30 secondes apres une copie (si le contenu n'a pas change).

## Ce qu'elle ne fait pas (version 0.1)

- **Aucune ecriture** : la base n'est jamais modifiee ni renvoyee dans OneDrive. Pas de creation ni d'edition d'entrees.
- **Pas de cle FIDO2 ni de YubiKey** : une base qui exige la cle sans mot de passe de secours ne peut pas s'ouvrir.
- Pas de saisie automatique dans d'autres apps, pas d'extension navigateur, pas de reseau.
- Pas de Touch ID / Face ID pour l'instant.

## Ce qui a ete verifie

- Le code se **compile et se lie** pour iPhone et iPad (arm64, iOS 16 minimum) avec Xcode 27.2 et Qt 6.8.3.
- Il a ete **lance sur le simulateur iPhone 18 Pro** (Qt 6.8.3 recompile pour le simulateur), avec une base de test KDBX 4 (Argon2) : ouverture avec le bon mot de passe (3 entrees listees), recherche, detail d'une entree (mot de passe masque, adresse, notes), mot de passe errone (message d'erreur, base non ouverte), verrouillage (retour a l'ecran de saisie, mot de passe efface).
- **Verifie sur un iPad Pro 11 pouces (M4)** (installation signee avec un compte Apple gratuit) : l'icone s'affiche, et une vraie base `.kdbx` s'ouvre depuis OneDrive via l'app Fichiers.
- **Non verifie** : la copie dans le presse-papiers et son effacement apres 30 s, le verrouillage a l'arriere-plan et apres 5 min, l'ouverture d'une base FIDO2 avec mot de passe de secours, le code TOTP, l'iPhone (simulateur seulement).
- Les tests du simulateur utilisent l'option CMake `KEEGO_IOS_UI_TEST` (desactivee par defaut, jamais pour une version a installer) qui deverrouille la base depuis des variables d'environnement.

## Compiler et installer (sur un Mac)

1. Installer Xcode, Qt 6.8.3 pour macOS **et** pour iOS (`aqt install-qt mac ios 6.8.3 ios`), puis les dependances vcpkg pour le triplet `arm64-ios` : `botan`, `minizip`, `zlib` (le port botan de KEEGO force `--os=ios` et desactive `getentropy`).
2. Lancer `ios/build-ios.sh` : verification de compilation, sans signature.
3. Pour installer sur un appareil : `ios/build-ios.sh --sign`, ouvrir `keego-ios.xcodeproj` dans Xcode, choisir votre equipe dans *Signing & Capabilities* (votre identifiant Apple), brancher l'iPhone ou l'iPad, puis *Run*.
   Avec un compte Apple gratuit, l'app expire apres 7 jours ; avec un compte payant, elle peut passer par TestFlight.

L'identifiant de paquet `com.keego.mobile` est provisoire : a remplacer par le votre dans `ios/CMakeLists.txt` si besoin.

## Securite

- Aucun reseau, aucune telemetrie, aucun secret dans les journaux.
- La base dechiffree reste en memoire uniquement et est liberee au verrouillage.
- Si le selecteur de fichiers fournit une copie dans le dossier temporaire de l'app, elle est supprimee quand on choisit une autre base.
