# Origine du code

Fork de KeePassXC-Browser (https://github.com/keepassxreboot/keepassxc-browser), étiquette `1.10.4.1`,
commit `8b0b2c4347126f4983f59ea7dd6ca2a2a667cf48`, licence GPL-3 (voir `LICENSE`).
Projet non officiel : aucun lien avec l'équipe KeePassXC.

## Modifications KEEGO

- `extension/manifest.json` : nom « KEEGO Browser », champ `key` (identifiant fixe de l'extension), `content/address.js` ajouté.
- `extension/background/client.js` : nom d'hôte de messagerie native `org.keego.browser` (au lieu de celui de KeePassXC).
- `extension/_locales/en` et `fr` : « KeePassXC » remplacé par « KEEGO » dans les textes.
- `extension/content/address.js` (nouveau) et `extension/content/fill.js` : remplissage des champs d'identité et d'adresse.
- Tout le reste est le code amont, non modifié (détection des formulaires, chiffrement, TOTP, enregistrement des identifiants).
