# KEEGO pour macOS

Statut : **expérimental, non testé**. Le code et le workflow ont été écrits sous Windows. Aucune compilation
macOS n'a encore été exécutée : le premier lancement du workflow peut échouer et demander des corrections.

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
