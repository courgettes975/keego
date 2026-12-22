# KEEGO pour macOS

Statut : **compile et lance sur un Mac, verifie sur l'essentiel**. Compilation locale du 22 decembre 2026 sur
un Mac Apple Silicon (macOS 27.2.1, Xcode, Qt 6.8.3, `~/keego-build/build.sh`), version 2.8.1-snapshot, signature
ad hoc. Verifie depuis le `.dmg` livre : `KEEGO.app` est en arm64, sa signature ad hoc est valide, la base de test
s'ouvre (groupes, entrees), la fiche d'une entree s'ouvre, le generateur de mots de passe marche, l'apercu affiche
le code a usage unique et les chiffres des mots de passe en couleur, et les fenetres Licence et Parametres
s'ouvrent. Captures : `dist/captures-2.8.1/shots/mac`. NON verifie : le reste de l'app sous macOS (modification et
enregistrement d'une base, saisie automatique, extension navigateur). Le workflow GitHub Actions n'a pas ete relance.

Licences : le `.app` embarque les textes (`COPYING`, `LICENSE.*`, `LICENCE-KEEGO.txt`) dans `Contents/Resources`
(regle `install(FILES ...)` de `src/CMakeLists.txt`) et le `.dmg` les copie aussi dans un dossier `Licences` a sa
racine. La fenetre Aide > Licence les lit dans ce dossier. Une premiere version du `.dmg` 2.8.1 les omettait : la
fenetre affichait « fichier introuvable ». La fenetre « A propos » n'est pas atteignable depuis les menus (le menu
Aide est reduit a Licence et Depot Git depuis le commit `6d12cf76`).

Note de test : KEEGO masque ses fenetres aux captures d'ecran. Pour en prendre, activer Affichage > Autoriser les
captures d'ecran dans l'instance testee (non memorise).

## Obtenir le paquet

1. Sur GitHub, onglet Actions, workflow « KEEGO macOS (non signe) », bouton « Run workflow ».
2. À la fin, télécharger l'artefact `KEEGO-macos-arm64-non-signe` (un `.dmg` et sa somme SHA-256).

Le workflow ne contient aucun secret et n'utilise aucun certificat Apple.

## Ce qui est construit

- Cible : Apple Silicon (arm64), macOS 12 ou plus récent. Pas de version Intel pour l'instant.
- Application `KEEGO.app`, identifiant `org.keego.keego`, icône KEEGO, proxy `keego-proxy` pour l'extension
  navigateur. Elle ne remplace pas une installation de KeePassXC.
- Qt 6.8.3 (aqtinstall) et dépendances via vcpkg, comme pour Windows.

## Limites connues

- **Clés FIDO2 (Feitian, YubiKey) : non disponibles.** Cette fonction s'appuie sur l'API WebAuthn de Windows.
  Sous macOS, une base protégée par clé de sécurité ne s'ouvre qu'avec le mot de passe de secours.
- Coffre de certificats PKCS#12 (API crypto Windows) : même réserve, non vérifié sous macOS.
- Tests unitaires désactivés dans ce workflow (certains sont propres à Windows).
- Le `.dmg` n'est **pas signé ni notarisé**. macOS bloquera le premier lancement : clic droit sur
  `KEEGO.app` puis « Ouvrir », ou Réglages Système > Confidentialité et sécurité > « Ouvrir quand même ».
  Une signature exige votre propre compte Apple Developer, à ne pas confondre avec le certificat de
  signature Windows.
- Si l'extension navigateur ne se connecte pas : activer l'intégration dans Paramètres > Intégration
  navigateur, comme sous Windows.

## Vérifier

Comparer la somme SHA-256 de l'artefact avec `KEEGO-macos.sha256`.
