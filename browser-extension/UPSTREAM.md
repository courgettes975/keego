# Origine du code

Fork de KeePassXC-Browser (https://github.com/keepassxreboot/keepassxc-browser), étiquette `1.10.4.1`,
commit `8b0b2c4347126f4983f59ea7dd6ca2a2a667cf48`, licence GPL-3 (voir `LICENSE`).
Projet non officiel : aucun lien avec l'équipe KeePassXC.

## Modifications KEEGO

- `extension/manifest.json` : nom « KEEGO Browser », champ `key` (identifiant fixe de l'extension), `content/address.js` ajouté.
- `extension/background/client.js` : nom d'hôte de messagerie native `org.keego.browser` (au lieu de celui de KeePassXC).
- `extension/_locales/` (37 langues) : « KeePassXC » et « KeePassXC-Browser » remplacés par « KEEGO » et « KEEGO Browser » dans les textes affichés (clés et identifiants internes inchangés).
- `extension/content/address.js` (nouveau) et `extension/content/fill.js` : remplissage des champs d'identité et d'adresse.
- Tout le reste est le code amont, non modifié (détection des formulaires, chiffrement, TOTP, enregistrement des identifiants).
- `extension/icons/` : icônes du manifeste, de la barre d'outils et des bannières remplacées par l'icône de KEEGO, générées par `utils/keego/make-extension-icons.ps1`. Les petits pictogrammes de champ (clé, OTP, verrou, aide) restent ceux de l'amont.
- Page « À propos » : la liste des contributeurs n'indique plus que Richard LAVALLEE et le bloc des soutiens amont est retiré. Les auteurs d'origine restent crédités ici et dans `LICENSE` ; le code dérivé reste sous GPL-3 (il ne peut pas être relicencié en MIT).
- Pages d'options et de fenêtre, notifications : titres, liens (dépôt KEEGO au lieu de keepassxc.org et des magasins d'extensions amont, retirés), noms de groupes par défaut « KEEGO Browser Passwords / Passkeys » (l'application reconnaît toujours l'ancien groupe « KeePassXC-Browser Passwords »), icône « déconnecté ». Restent volontairement inchangés : identifiants internes (noms de fonctions, actions de messagerie, clés de réglages), le nom de la donnée de connexion « KeePassXC-Browser Settings » stockée dans les bases (compatibilité), et la mention d'origine dans `LICENSE`, `ORIGINE.md` et ce fichier.
